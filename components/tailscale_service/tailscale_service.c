#include "tailscale_service.h"
#include "microlink.h"
/* Only for the state of the DERP relay, which the public API does not show.
 * An internal header: check this use before the pinned version is raised. */
#include "microlink_internal.h"
#include "wifi_manager.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include <string.h>

#define POLL_MS 500
#define STOPPED_BIT BIT0
/* What the radio waits for before it goes off; joining a network must not hang on it. */
#define RADIO_STOP_WAIT_MS 5000
#define NVS_NAMESPACE "tailscale"
#define NVS_KEY_ENABLED "enabled"
#define NVS_KEY_LOGOUT "logout"

static const char *TAG = "tailscale";

_Static_assert(sizeof(((tailscale_snapshot_t *)0)->login_url) >= MICROLINK_AUTH_URL_MAX,
               "the login address does not fit");

static TaskHandle_t task;
static EventGroupHandle_t events;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
/* Guarded by lock. */
static tailscale_snapshot_t snapshot;
static bool standby_requested, logout_requested, hold_requested;

/* Owned by the task. */
static microlink_t *client;
static tailscale_client_t client_state;
static tailscale_rules_t rules;
static bool logout_saved; /* in NVS, so that a power cut does not lose a log out */

/* MicroLink keeps the pointers of its configuration. No auth key: interactive login. */
static const microlink_config_t config = {
    .auth_key = "",
    .enable_derp = true,
    .enable_stun = true,
    .enable_disco = true,
};

static bool load_flag(const char *key)
{
    nvs_handle_t nvs;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) return false;
    uint8_t value = 0;
    const esp_err_t result = nvs_get_u8(nvs, key, &value);
    nvs_close(nvs);
    return result == ESP_OK && value;
}

static void save_flag(const char *key, bool on)
{
    nvs_handle_t nvs;
    esp_err_t result = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (result == ESP_OK) {
        result = nvs_set_u8(nvs, key, on);
        if (result == ESP_OK) result = nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (result != ESP_OK) ESP_LOGW(TAG, "%s not saved: %s", key, esp_err_to_name(result));
}

static bool keys_stored(void)
{
    nvs_handle_t nvs;
    if (nvs_open("microlink", NVS_READONLY, &nvs) != ESP_OK) return false;
    size_t size = 0;
    const esp_err_t result = nvs_get_blob(nvs, "machine_pri", NULL, &size);
    nvs_close(nvs);
    return result == ESP_OK;
}

/* The library reports no errors here, so the keys are looked up again. */
static bool erase_login(void)
{
    microlink_factory_reset();
    const bool erased = !keys_stored();
    if (erased) {
        save_flag(NVS_KEY_LOGOUT, false);
        logout_saved = false;
    } else {
        ESP_LOGW(TAG, "Keys not erased"); /* tried again before the next start */
    }
    portENTER_CRITICAL(&lock);
    logout_requested = false;
    portEXIT_CRITICAL(&lock);
    return erased;
}

/* Only with an address, so that Wi-Fi is on: the keys need its entropy. */
static tailscale_start_t start_client(void)
{
    if (logout_saved && !erase_login()) return TAILSCALE_START_FAILED;
    size_t free_ram = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    size_t block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    if (!tailscale_rules_memory(free_ram, block)) {
        ESP_LOGW(TAG, "Not enough internal RAM: %u free, largest block %u", (unsigned)free_ram, (unsigned)block);
        return TAILSCALE_START_NO_MEMORY;
    }
    if (!client) {
        nvs_stats_t stats;
        if (nvs_get_stats(NULL, &stats) != ESP_OK ||
            !tailscale_rules_space(stats.available_entries, keys_stored())) {
            ESP_LOGW(TAG, "No room in NVS for the keys and the peer cache");
            return TAILSCALE_START_NO_SPACE;
        }
        client = microlink_init(&config);
        if (!client) return TAILSCALE_START_FAILED;
        client_state = TAILSCALE_CLIENT_STOPPED;
    }
    const esp_err_t result = microlink_start(client);
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "Start failed: %s", esp_err_to_name(result));
        microlink_destroy(client);
        client = NULL;
        client_state = TAILSCALE_CLIENT_NONE;
        return TAILSCALE_START_FAILED;
    }
    client_state = TAILSCALE_CLIENT_RUNNING;
    free_ram = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    ESP_LOGI(TAG, "Started: %u internal RAM free, largest block %u", (unsigned)free_ram, (unsigned)block);
    return TAILSCALE_START_OK;
}

/* May take CONFIG_ML_STOP_TIMEOUT_MS. */
static void stop_client(void)
{
    client_state = microlink_stop(client) == ESP_OK ? TAILSCALE_CLIENT_STOPPED : TAILSCALE_CLIENT_STOPPING;
}

static void destroy_client(void)
{
    microlink_destroy(client);
    client = NULL;
    client_state = TAILSCALE_CLIENT_NONE;
}

static tailscale_link_t client_link(void)
{
    switch (microlink_get_state(client)) {
    case ML_STATE_NEEDS_LOGIN: return TAILSCALE_LINK_NEEDS_LOGIN;
    case ML_STATE_CONNECTED: return TAILSCALE_LINK_CONNECTED;
    case ML_STATE_AUTH_FAILED: return TAILSCALE_LINK_REJECTED;
    default: return TAILSCALE_LINK_CONNECTING;
    }
}

static tailscale_relay_t relay_state(void)
{
    if (client_state != TAILSCALE_CLIENT_RUNNING || client_link() != TAILSCALE_LINK_CONNECTED)
        return TAILSCALE_RELAY_UNKNOWN;
    return client->derp.connected ? TAILSCALE_RELAY_UP : TAILSCALE_RELAY_DOWN;
}

static void read_peers(tailscale_snapshot_t *out)
{
    const int slots = microlink_get_peer_count(client);
    for (int i = 0; i < slots; ++i) {
        microlink_peer_info_t peer = {0};
        /* A removed peer leaves an empty slot behind. */
        if (microlink_get_peer_info(client, i, &peer) != ESP_OK || !peer.vpn_ip) continue;
        if (out->peer_count < TAILSCALE_PEER_NAMES) {
            tailscale_peer_t *kept = &out->peers[out->peer_count];
            memcpy(kept->name, peer.hostname, sizeof(kept->name) - 1);
            kept->online = peer.online;
        }
        ++out->peer_count;
    }
}

static void publish(const tailscale_conditions_t *now)
{
    static tailscale_snapshot_t next; /* too large for the task stack */
    memset(&next, 0, sizeof(next));
    const bool running = client_state == TAILSCALE_CLIENT_RUNNING;
    const uint32_t address = running ? microlink_get_vpn_ip(client) : 0;
    const tailscale_link_t link = running ? client_link() : TAILSCALE_LINK_CONNECTING;
    next.state = tailscale_rules_state(&rules, now, client_state, link, address);
    if (next.state == TAILSCALE_NEEDS_LOGIN &&
        microlink_get_auth_url(client, next.login_url, sizeof(next.login_url)) != ESP_OK) {
        next.state = TAILSCALE_STARTING;
    }
    if (next.state == TAILSCALE_CONNECTED) {
        microlink_ip_to_str(address, next.address);
        next.relay_down = relay_state() == TAILSCALE_RELAY_DOWN;
        read_peers(&next);
    }
    strlcpy(next.device_name, microlink_default_device_name(), sizeof(next.device_name));
    portENTER_CRITICAL(&lock);
    next.enabled = snapshot.enabled; /* the UI may have switched it meanwhile */
    snapshot = next;
    portEXIT_CRITICAL(&lock);
}

static void service_task(void *arg)
{
    (void)arg;
    bool saved = snapshot.enabled;
    for (;;) {
        portENTER_CRITICAL(&lock);
        tailscale_conditions_t now = {.enabled = snapshot.enabled, .standby = standby_requested};
        const bool logout = logout_requested;
        const bool hold = hold_requested;
        hold_requested = false;
        portEXIT_CRITICAL(&lock);
        now.has_ip = wifi_manager_is_connected();
        now.relay = relay_state();

        if (now.enabled != saved) {
            save_flag(NVS_KEY_ENABLED, now.enabled);
            saved = now.enabled;
        }
        if (logout && !logout_saved) {
            save_flag(NVS_KEY_LOGOUT, true);
            logout_saved = true;
        }
        if (hold) tailscale_rules_hold(&rules);
        const tailscale_action_t action =
            tailscale_rules_step(&rules, &now, client_state, logout, esp_timer_get_time());
        switch (action) {
        case TAILSCALE_DO_START:
            tailscale_rules_started(&rules, start_client(), esp_timer_get_time());
            break;
        case TAILSCALE_DO_STOP:
            client_state = TAILSCALE_CLIENT_STOPPING;
            publish(&now); /* the stop takes a while */
            stop_client();
            break;
        case TAILSCALE_DO_DESTROY: destroy_client(); break;
        case TAILSCALE_DO_ERASE: erase_login(); break;
        case TAILSCALE_DO_NOTHING: break;
        }
        publish(&now);
        if (client_state == TAILSCALE_CLIENT_NONE || client_state == TAILSCALE_CLIENT_STOPPED)
            xEventGroupSetBits(events, STOPPED_BIT);
        /* A held service still watches for the address to go. */
        const bool idle = !now.enabled && client_state == TAILSCALE_CLIENT_NONE && !rules.held;
        /* A stop or a destroy may be followed by the next step at once. */
        const bool again = action == TAILSCALE_DO_STOP || action == TAILSCALE_DO_DESTROY;
        /* Even then a short wait: the idle task frees the stacks of a stopped client. */
        ulTaskNotifyTake(pdTRUE, again ? pdMS_TO_TICKS(100) : idle ? portMAX_DELAY : pdMS_TO_TICKS(POLL_MS));
    }
}

static void wake(void)
{
    if (task) xTaskNotifyGive(task);
}

static void radio_stopping(void)
{
    tailscale_service_stop_for_shutdown(RADIO_STOP_WAIT_MS);
}

bool tailscale_service_init(void)
{
    if (task) return true;
    events = xEventGroupCreate();
    if (!events) return false;
    snapshot.enabled = load_flag(NVS_KEY_ENABLED);
    logout_requested = logout_saved = load_flag(NVS_KEY_LOGOUT);
    if (xTaskCreate(service_task, "tailscale", 6144, NULL, 4, &task) != pdPASS) return false;
    wifi_manager_set_radio_stop_hook(radio_stopping);
    return true;
}

void tailscale_service_enable(bool enable)
{
    portENTER_CRITICAL(&lock);
    snapshot.enabled = enable;
    portEXIT_CRITICAL(&lock);
    wake();
}

void tailscale_service_set_standby(bool standby)
{
    portENTER_CRITICAL(&lock);
    standby_requested = standby;
    portEXIT_CRITICAL(&lock);
    wake();
}

void tailscale_service_logout(void)
{
    portENTER_CRITICAL(&lock);
    snapshot.enabled = false;
    logout_requested = true;
    portEXIT_CRITICAL(&lock);
    wake();
}

void tailscale_service_snapshot(tailscale_snapshot_t *out)
{
    portENTER_CRITICAL(&lock);
    *out = snapshot;
    portEXIT_CRITICAL(&lock);
}

void tailscale_service_stop_for_shutdown(uint32_t timeout_ms)
{
    if (!task) return;
    /* A bit left from an earlier pass must not count. */
    xEventGroupClearBits(events, STOPPED_BIT);
    portENTER_CRITICAL(&lock);
    hold_requested = true;
    portEXIT_CRITICAL(&lock);
    wake();
    if (!(xEventGroupWaitBits(events, STOPPED_BIT, pdFALSE, pdTRUE, pdMS_TO_TICKS(timeout_ms)) & STOPPED_BIT))
        ESP_LOGW(TAG, "Still stopping");
}
