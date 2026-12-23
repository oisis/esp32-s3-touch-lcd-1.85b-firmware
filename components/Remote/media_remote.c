#include "media_remote.h"
#include <stdatomic.h>
#include <string.h>
#include <sys/param.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/ble_store.h"
#include "host/util/util.h"
#include "store/config/ble_store_config.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

/* Everything below that is not marked otherwise belongs to the Bluetooth host task.
   Other tasks only set bits in s_commands and wake it up. */

void ble_store_config_init(void);

static const char *TAG = "remote";

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static media_remote_status_t s_status;      /* under s_lock */
static StaticSemaphore_t s_gate_memory;
static SemaphoreHandle_t s_gate;            /* s_running does not change while it is held */
static bool s_running;
static atomic_uint s_commands;
static atomic_uchar s_battery = 0xff;
static struct ble_npl_event s_command_event;

static uint8_t s_address_type;
static bool s_pairing;
static ble_addr_t s_known[CONFIG_BT_NIMBLE_MAX_BONDS];
static int s_known_count;

static struct {
    uint16_t handle;
    bool accepted;          /* encrypted, and a device we want */
    bool refused;           /* its keys were not stored */
    bool keys_wanted;       /* subscribed to the key report */
    bool has_track;
    uint8_t ams_attempts;
    uint16_t ams_start, ams_end;
    uint16_t ams_command, ams_update, ams_update_end, ams_update_cccd;
    ams_track_t track;
} s_link = {.handle = BLE_HS_CONN_HANDLE_NONE};
static struct ble_npl_callout s_ams_retry, s_advertise_retry, s_handshake_limit;

static void publish(void)
{
    media_remote_status_t status = {
        .state = s_link.accepted ? MEDIA_REMOTE_CONNECTED : s_pairing ? MEDIA_REMOTE_PAIRING : MEDIA_REMOTE_WAITING,
        .has_track = s_link.has_track,
        .paired = (uint8_t)s_known_count,
        .track = s_link.track,
    };
    portENTER_CRITICAL(&s_lock);
    s_status = status;
    portEXIT_CRITICAL(&s_lock);
}

static void load_known(void)
{
    if (ble_store_util_bonded_peers(s_known, &s_known_count, CONFIG_BT_NIMBLE_MAX_BONDS) != 0) s_known_count = 0;
}

static bool is_known(const ble_addr_t *address)
{
    for (int i = 0; i < s_known_count; ++i) {
        if (ble_addr_cmp(&s_known[i], address) == 0) return true;
    }
    return false;
}

/* NimBLE stores the keys of a new device before it asks anyone. A device that comes uninvited,
   or that claims to be one of the paired devices, must not get that far. */
static int store_write(int type, const union ble_store_value *value)
{
    const bool keys = type == BLE_STORE_OBJ_TYPE_OUR_SEC || type == BLE_STORE_OBJ_TYPE_PEER_SEC;
    if (keys && !s_link.refused && (!s_pairing || is_known(&value->sec.peer_addr))) s_link.refused = true;
    if (s_link.refused && (keys || type == BLE_STORE_OBJ_TYPE_PEER_ADDR)) return BLE_HS_EREJECT;
    return ble_store_config_write(type, value);
}

/* ---- What the board offers: keys, battery level and the identity that key devices must have. ---- */

enum { KEY_REPORT_ID = 1 };
static uint16_t s_key_handle;

static const uint8_t REPORT_MAP[] = {
    0x05, 0x0c,             /* Usage Page (Consumer) */
    0x09, 0x01,             /* Usage (Consumer Control) */
    0xa1, 0x01,             /* Collection (Application) */
    0x85, KEY_REPORT_ID,
    0x15, 0x00,             /* Logical Minimum 0 */
    0x26, 0xff, 0x03,       /* Logical Maximum 0x3ff */
    0x19, 0x00,             /* Usage Minimum 0 */
    0x2a, 0xff, 0x03,       /* Usage Maximum 0x3ff */
    0x75, 0x10,             /* one field of 16 bits */
    0x95, 0x01,
    0x81, 0x00,             /* Input (Data, Array) */
    0xc0,
};
static const uint8_t HID_INFORMATION[] = {0x11, 0x01, 0x00, 0x02};      /* HID 1.11, no country, connectable */
static const uint8_t KEY_REPORT[] = {0, 0};                             /* nothing is held down */
static const uint8_t REPORT_REFERENCE[] = {KEY_REPORT_ID, 1};           /* input report */
static const uint8_t PNP_ID[] = {0x01, 0xe5, 0x02, 0x01, 0x00, 0x01, 0x00}; /* Espressif's Bluetooth company number */

typedef struct { const uint8_t *data; size_t size; } blob_t;
static const blob_t BLOB_MAP = {REPORT_MAP, sizeof(REPORT_MAP)};
static const blob_t BLOB_INFORMATION = {HID_INFORMATION, sizeof(HID_INFORMATION)};
static const blob_t BLOB_REPORT = {KEY_REPORT, sizeof(KEY_REPORT)};
static const blob_t BLOB_REFERENCE = {REPORT_REFERENCE, sizeof(REPORT_REFERENCE)};
static const blob_t BLOB_PNP = {PNP_ID, sizeof(PNP_ID)};

static int read_blob(uint16_t connection, uint16_t attribute, struct ble_gatt_access_ctxt *access, void *arg)
{
    const blob_t *blob = arg;
    return os_mbuf_append(access->om, blob->data, blob->size) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static int read_battery(uint16_t connection, uint16_t attribute, struct ble_gatt_access_ctxt *access, void *arg)
{
    const uint8_t percent = atomic_load(&s_battery);
    if (percent > 100) return BLE_ATT_ERR_UNLIKELY;
    return os_mbuf_append(access->om, &percent, 1) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

/* The host tells when it sleeps; the board has nothing to do then. */
static int write_ignored(uint16_t connection, uint16_t attribute, struct ble_gatt_access_ctxt *access, void *arg)
{
    return 0;
}

#define READ_SAFE (BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC)
static const struct ble_gatt_svc_def SERVICES[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0x1812),     /* Human Interface Device */
        .characteristics = (struct ble_gatt_chr_def[]) {
            {.uuid = BLE_UUID16_DECLARE(0x2a4a), .access_cb = read_blob, .arg = (void *)&BLOB_INFORMATION, .flags = READ_SAFE},
            {.uuid = BLE_UUID16_DECLARE(0x2a4b), .access_cb = read_blob, .arg = (void *)&BLOB_MAP, .flags = READ_SAFE},
            {.uuid = BLE_UUID16_DECLARE(0x2a4c), .access_cb = write_ignored,
             .flags = BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE_ENC},
            {
                .uuid = BLE_UUID16_DECLARE(0x2a4d), .access_cb = read_blob, .arg = (void *)&BLOB_REPORT,
                .val_handle = &s_key_handle,
                .flags = READ_SAFE | BLE_GATT_CHR_F_NOTIFY | BLE_GATT_CHR_F_NOTIFY_INDICATE_ENC,
                .descriptors = (struct ble_gatt_dsc_def[]) {
                    {.uuid = BLE_UUID16_DECLARE(0x2908), .access_cb = read_blob, .arg = (void *)&BLOB_REFERENCE,
                     .att_flags = BLE_ATT_F_READ | BLE_ATT_F_READ_ENC},
                    {0},
                },
            },
            {0},
        },
    }, {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0x180f),     /* Battery */
        .characteristics = (struct ble_gatt_chr_def[]) {
            {.uuid = BLE_UUID16_DECLARE(0x2a19), .access_cb = read_battery, .flags = READ_SAFE},
            {0},
        },
    }, {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0x180a),     /* Device Information */
        .characteristics = (struct ble_gatt_chr_def[]) {
            {.uuid = BLE_UUID16_DECLARE(0x2a50), .access_cb = read_blob, .arg = (void *)&BLOB_PNP, .flags = BLE_GATT_CHR_F_READ},
            {0},
        },
    },
    {0},
};

static void disconnect(void)
{
    if (s_link.handle != BLE_HS_CONN_HANDLE_NONE) ble_gap_terminate(s_link.handle, BLE_ERR_REM_USER_CONN_TERM);
}

static void press(uint16_t usage)
{
    const uint8_t down[] = {(uint8_t)usage, (uint8_t)(usage >> 8)};
    const uint8_t *reports[] = {down, KEY_REPORT};
    for (int i = 0; i < 2; ++i) {
        struct os_mbuf *message = ble_hs_mbuf_from_flat(reports[i], sizeof(down));
        const int error = message ? ble_gatts_notify_custom(s_link.handle, s_key_handle, message) : BLE_HS_ENOMEM;
        if (error == 0) continue;
        ESP_LOGW(TAG, "Key not sent: %d", error);
        if (i == 1) disconnect();       /* the only other way to let the key go */
        return;
    }
}

/* ---- What an iPhone or iPad offers. Each step starts the next one from its callback. ---- */

/* 89D3502B-0F36-433A-8EF4-C502AD55F8DC and its characteristics, lowest byte first. */
static const ble_uuid128_t AMS_SERVICE = BLE_UUID128_INIT(
    0xdc, 0xf8, 0x55, 0xad, 0x02, 0xc5, 0xf4, 0x8e, 0x3a, 0x43, 0x36, 0x0f, 0x2b, 0x50, 0xd3, 0x89);
/* 9B3C81D8-57B1-4A8A-B8DF-0E56F7CA51C2 */
static const ble_uuid128_t AMS_COMMAND = BLE_UUID128_INIT(
    0xc2, 0x51, 0xca, 0xf7, 0x56, 0x0e, 0xdf, 0xb8, 0x8a, 0x4a, 0xb1, 0x57, 0xd8, 0x81, 0x3c, 0x9b);
/* 2F7CABCE-808D-411F-9A0C-BB92BA96C102 */
static const ble_uuid128_t AMS_UPDATE = BLE_UUID128_INIT(
    0x02, 0xc1, 0x96, 0xba, 0x92, 0xbb, 0x0c, 0x9a, 0x1f, 0x41, 0x8d, 0x80, 0xce, 0xab, 0x7c, 0x2f);

static bool same_link(uint16_t connection)
{
    return s_link.accepted && connection == s_link.handle;
}

static int player_watched(uint16_t connection, const struct ble_gatt_error *error, struct ble_gatt_attr *attribute, void *arg)
{
    if (!same_link(connection)) return 0;
    if (error->status != 0) { ESP_LOGW(TAG, "Player state unavailable: %d", error->status); return 0; }
    s_link.has_track = true;
    ESP_LOGI(TAG, "Apple Media Service ready");
    publish();
    return 0;
}

static int track_watched(uint16_t connection, const struct ble_gatt_error *error, struct ble_gatt_attr *attribute, void *arg)
{
    static const uint8_t PLAYER[] = {AMS_ENTITY_PLAYER, AMS_PLAYER_PLAYBACK};
    if (!same_link(connection)) return 0;
    if (error->status != 0) { ESP_LOGW(TAG, "Track unavailable: %d", error->status); return 0; }
    ble_gattc_write_flat(connection, s_link.ams_update, PLAYER, sizeof(PLAYER), player_watched, NULL);
    return 0;
}

static int updates_on(uint16_t connection, const struct ble_gatt_error *error, struct ble_gatt_attr *attribute, void *arg)
{
    static const uint8_t TRACK[] = {AMS_ENTITY_TRACK, AMS_TRACK_ARTIST, AMS_TRACK_TITLE};
    if (!same_link(connection)) return 0;
    if (error->status != 0) { ESP_LOGW(TAG, "Updates refused: %d", error->status); return 0; }
    ble_gattc_write_flat(connection, s_link.ams_update, TRACK, sizeof(TRACK), track_watched, NULL);
    return 0;
}

static int found_descriptor(uint16_t connection, const struct ble_gatt_error *error, uint16_t characteristic,
                            const struct ble_gatt_dsc *descriptor, void *arg)
{
    static const uint8_t ON[] = {1, 0};
    if (!same_link(connection)) return 0;
    if (error->status == 0) {
        if (ble_uuid_u16(&descriptor->uuid.u) == BLE_GATT_DSC_CLT_CFG_UUID16) s_link.ams_update_cccd = descriptor->handle;
    } else if (error->status == BLE_HS_EDONE && s_link.ams_update_cccd) {
        ble_gattc_write_flat(connection, s_link.ams_update_cccd, ON, sizeof(ON), updates_on, NULL);
    }
    return 0;
}

static int found_characteristic(uint16_t connection, const struct ble_gatt_error *error,
                                const struct ble_gatt_chr *characteristic, void *arg)
{
    if (!same_link(connection)) return 0;
    if (error->status == 0) {
        /* A characteristic ends where the next one begins. */
        if (s_link.ams_update && !s_link.ams_update_end) s_link.ams_update_end = characteristic->def_handle - 1;
        if (ble_uuid_cmp(&characteristic->uuid.u, &AMS_COMMAND.u) == 0) s_link.ams_command = characteristic->val_handle;
        if (ble_uuid_cmp(&characteristic->uuid.u, &AMS_UPDATE.u) == 0) s_link.ams_update = characteristic->val_handle;
    } else if (error->status == BLE_HS_EDONE && s_link.ams_command && s_link.ams_update) {
        if (!s_link.ams_update_end) s_link.ams_update_end = s_link.ams_end;
        ble_gattc_disc_all_dscs(connection, s_link.ams_update, s_link.ams_update_end, found_descriptor, NULL);
    }
    return 0;
}

static int found_service(uint16_t connection, const struct ble_gatt_error *error,
                         const struct ble_gatt_svc *service, void *arg)
{
    if (!same_link(connection)) return 0;
    if (error->status == 0) {
        s_link.ams_start = service->start_handle;
        s_link.ams_end = service->end_handle;
    } else if (s_link.ams_end) {
        /* One request at a time: the search for services has ended here. */
        ble_gattc_disc_all_chrs(connection, s_link.ams_start, s_link.ams_end, found_characteristic, NULL);
    } else if (s_link.ams_attempts < 3) {
        /* The phone may add the service a moment after it encrypts the link. */
        ble_npl_callout_reset(&s_ams_retry, ble_npl_time_ms_to_ticks32(2000));
    }
    return 0;
}

static void find_ams(struct ble_npl_event *event)
{
    if (!s_link.accepted || s_link.ams_end) return;
    ++s_link.ams_attempts;
    const int error = ble_gattc_disc_svc_by_uuid(s_link.handle, &AMS_SERVICE.u, found_service, NULL);
    if (error != 0) ESP_LOGW(TAG, "Service search failed: %d", error);
}

/* ---- Connection ---- */

static int gap_event(struct ble_gap_event *event, void *arg);

static void advertise(struct ble_npl_event *event)
{
    if (s_link.handle != BLE_HS_CONN_HANDLE_NONE) return;
    static const ble_uuid16_t HID = BLE_UUID16_INIT(0x1812);
    /* Only a board that pairs shows up in the list of new devices. */
    struct ble_hs_adv_fields fields = {
        .flags = BLE_HS_ADV_F_BREDR_UNSUP | (s_pairing ? BLE_HS_ADV_F_DISC_GEN : 0),
        .uuids16 = &HID, .num_uuids16 = 1, .uuids16_is_complete = 1,
        .sol_uuids128 = &AMS_SERVICE, .sol_num_uuids128 = 1,
        .appearance = 0x0180, .appearance_is_present = 1,       /* remote control */
    };
    const struct ble_hs_adv_fields answer = {
        .name = (const uint8_t *)MEDIA_REMOTE_NAME, .name_len = sizeof(MEDIA_REMOTE_NAME) - 1, .name_is_complete = 1,
    };
    const struct ble_gap_adv_params parameters = {
        .conn_mode = BLE_GAP_CONN_MODE_UND,
        .disc_mode = s_pairing ? BLE_GAP_DISC_MODE_GEN : BLE_GAP_DISC_MODE_NON,
        .itvl_min = BLE_GAP_ADV_ITVL_MS(30), .itvl_max = BLE_GAP_ADV_ITVL_MS(60),
    };
    if (ble_gap_adv_active()) ble_gap_adv_stop();
    int error = ble_gap_adv_set_fields(&fields);
    if (error == 0) error = ble_gap_adv_rsp_set_fields(&answer);
    if (error == 0) error = ble_gap_adv_start(s_address_type, NULL, BLE_HS_FOREVER, &parameters, gap_event, NULL);
    if (error != 0 && error != BLE_HS_EDISABLED) {
        /* The connection that just failed may still hold the only slot. */
        ESP_LOGW(TAG, "Advertising failed: %d", error);
        ble_npl_callout_reset(&s_advertise_retry, ble_npl_time_ms_to_ticks32(500));
    }
}

/* Linux drops a link after 0.4 s of silence, too soon for a weak signal. Others allow more by themselves. */
static void ask_for_patience(void)
{
    struct ble_gap_conn_desc link;
    if (ble_gap_conn_find(s_link.handle, &link) != 0 || link.supervision_timeout >= 60) return;
    const struct ble_gap_upd_params parameters = {
        .itvl_min = BLE_GAP_CONN_ITVL_MS(30), .itvl_max = BLE_GAP_CONN_ITVL_MS(50),
        .latency = 0, .supervision_timeout = BLE_GAP_SUPERVISION_TIMEOUT_MS(4000),
    };
    const int error = ble_gap_update_params(s_link.handle, &parameters);
    if (error != 0) ESP_LOGW(TAG, "Longer timeout not requested: %d", error);
}

/* A device that does nothing would keep all others out. */
static void end_handshake(struct ble_npl_event *event)
{
    if (!s_link.accepted) disconnect();
}

/* The link is encrypted. A new device may stay only while pairing, a paired one only while not. */
static void check_device(void)
{
    struct ble_gap_conn_desc peer;
    if (ble_gap_conn_find(s_link.handle, &peer) != 0) return;
    const bool known = is_known(&peer.peer_id_addr);
    if (!peer.sec_state.encrypted || !peer.sec_state.bonded || s_link.refused || known == s_pairing) {
        ESP_LOGI(TAG, "Device refused: %s", known ? "pairing a new one" : "not paired");
        disconnect();
        return;
    }
    ble_npl_callout_stop(&s_handshake_limit);
    s_link.accepted = true;
    s_pairing = false;
    load_known();
    ESP_LOGI(TAG, "Connected, %d paired", s_known_count);
    publish();
    find_ams(NULL);
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status != 0) { advertise(NULL); return 0; }
        memset(&s_link, 0, sizeof(s_link));
        s_link.handle = event->connect.conn_handle;
        /* Longer than the 30 s that NimBLE gives a person to confirm on the other side. */
        ble_npl_callout_reset(&s_handshake_limit, ble_npl_time_ms_to_ticks32(35000));
        ask_for_patience();
        if (ble_gap_security_initiate(s_link.handle) != 0) disconnect();
        return 0;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "Disconnected: %d", event->disconnect.reason);
        memset(&s_link, 0, sizeof(s_link));
        s_link.handle = BLE_HS_CONN_HANDLE_NONE;
        ble_npl_callout_stop(&s_ams_retry);
        ble_npl_callout_stop(&s_handshake_limit);
        publish();
        advertise(NULL);
        return 0;
    case BLE_GAP_EVENT_ENC_CHANGE:
        if (event->enc_change.status == 0) {
            if (!s_link.accepted) check_device();
        } else {
            ESP_LOGW(TAG, "Encryption failed: %d", event->enc_change.status);
            disconnect();
        }
        return 0;
    case BLE_GAP_EVENT_REPEAT_PAIRING: {
        /* The device forgot the board, or it only pretends to be the paired one. */
        struct ble_gap_conn_desc peer;
        if (!s_pairing || ble_gap_conn_find(event->repeat_pairing.conn_handle, &peer) != 0) {
            ESP_LOGI(TAG, "Device refused: not pairing");
            disconnect();   /* it would hold the only connection until it gives up */
            return BLE_GAP_REPEAT_PAIRING_IGNORE;
        }
        ble_store_util_delete_peer(&peer.peer_id_addr);
        load_known();       /* it is new now, even if this attempt breaks off */
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.attr_handle == s_key_handle) s_link.keys_wanted = event->subscribe.cur_notify;
        return 0;
    case BLE_GAP_EVENT_NOTIFY_RX: {
        if (!same_link(event->notify_rx.conn_handle) || event->notify_rx.attr_handle != s_link.ams_update) return 0;
        static uint8_t message[256];
        uint16_t size = 0;
        const uint16_t wanted = MIN(OS_MBUF_PKTLEN(event->notify_rx.om), sizeof(message));
        if (os_mbuf_copydata(event->notify_rx.om, 0, wanted, message) == 0) size = wanted;
        if (ams_parse_update(message, size, &s_link.track)) publish();
        return 0;
    }
    default:
        return 0;
    }
}

/* A full list makes room by dropping the oldest device, but only for a pairing the user asked for. */
static int store_full(struct ble_store_status_event *event, void *arg)
{
    return s_pairing ? ble_store_util_status_rr(event, arg) : BLE_HS_EUNKNOWN;
}

static void send_key(media_remote_command_t key)
{
    static const uint16_t USAGES[] = {
        [MEDIA_REMOTE_PLAY_PAUSE] = 0xcd, [MEDIA_REMOTE_NEXT] = 0xb5, [MEDIA_REMOTE_PREVIOUS] = 0xb6,
        [MEDIA_REMOTE_VOLUME_UP] = 0xe9, [MEDIA_REMOTE_VOLUME_DOWN] = 0xea,
    };
    static const uint8_t AMS_KEYS[] = {
        [MEDIA_REMOTE_PLAY_PAUSE] = 2, [MEDIA_REMOTE_NEXT] = 3, [MEDIA_REMOTE_PREVIOUS] = 4,
        [MEDIA_REMOTE_VOLUME_UP] = 5, [MEDIA_REMOTE_VOLUME_DOWN] = 6,
    };
    if (!s_link.accepted) return;
    if (s_link.has_track) {
        const int error = ble_gattc_write_flat(s_link.handle, s_link.ams_command, &AMS_KEYS[key], 1, NULL, NULL);
        if (error != 0) ESP_LOGW(TAG, "Command not sent: %d", error);
    } else if (s_link.keys_wanted) {
        press(USAGES[key]);
    }
}

static void run_commands(struct ble_npl_event *event)
{
    const unsigned commands = atomic_exchange(&s_commands, 0);
    if (!ble_hs_synced()) return;
    for (int key = MEDIA_REMOTE_PLAY_PAUSE; key <= MEDIA_REMOTE_VOLUME_DOWN; ++key) {
        if (commands & (1u << key)) send_key((media_remote_command_t)key);
    }
    if (!(commands & (1u << MEDIA_REMOTE_PAIR | 1u << MEDIA_REMOTE_CANCEL | 1u << MEDIA_REMOTE_FORGET))) return;
    if (commands & (1u << MEDIA_REMOTE_FORGET)) {
        ble_store_clear();
        load_known();
    }
    s_pairing = (commands & (1u << MEDIA_REMOTE_PAIR)) || s_known_count == 0;
    if (s_link.accepted && !(commands & (1u << MEDIA_REMOTE_PAIR | 1u << MEDIA_REMOTE_FORGET))) s_pairing = false;
    else disconnect();
    publish();
    advertise(NULL);    /* now, or after the connection is gone */
}

static void on_sync(void)
{
    int error = ble_hs_util_ensure_addr(0);
    if (error == 0) error = ble_hs_id_infer_auto(0, &s_address_type);
    if (error != 0) { ESP_LOGE(TAG, "No Bluetooth address: %d", error); return; }
    ble_hs_cfg.store_write_cb = store_write;    /* NimBLE sets its own when it starts */
    load_known();
    s_pairing = s_known_count == 0;
    publish();
    advertise(NULL);
}

static void on_reset(int reason)
{
    ESP_LOGE(TAG, "Bluetooth restarts: %d", reason);
}

static void host_task(void *arg)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

/* ---- Other tasks ---- */

esp_err_t media_remote_start(void)
{
    if (!s_gate) s_gate = xSemaphoreCreateMutexStatic(&s_gate_memory);
    memset(&s_link, 0, sizeof(s_link));
    s_link.handle = BLE_HS_CONN_HANDLE_NONE;
    s_known_count = 0;
    atomic_store(&s_commands, 0);

    const esp_err_t started = nimble_port_init();
    if (started != ESP_OK) { ESP_LOGE(TAG, "Bluetooth did not start: %s", esp_err_to_name(started)); return started; }
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.store_status_cb = store_full;
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    int error = ble_gatts_count_cfg(SERVICES);
    if (error == 0) error = ble_gatts_add_svcs(SERVICES);
    if (error == 0) error = ble_svc_gap_device_name_set(MEDIA_REMOTE_NAME);
    if (error == 0) error = ble_svc_gap_device_appearance_set(0x0180);
    if (error != 0) {
        ESP_LOGE(TAG, "Services not added: %d", error);
        nimble_port_deinit();
        return ESP_FAIL;
    }
    ble_store_config_init();
    ble_npl_event_init(&s_command_event, run_commands, NULL);
    ble_npl_callout_init(&s_ams_retry, nimble_port_get_dflt_eventq(), find_ams, NULL);
    ble_npl_callout_init(&s_advertise_retry, nimble_port_get_dflt_eventq(), advertise, NULL);
    ble_npl_callout_init(&s_handshake_limit, nimble_port_get_dflt_eventq(), end_handshake, NULL);
    nimble_port_freertos_init(host_task);
    xSemaphoreTake(s_gate, portMAX_DELAY);
    s_running = true;
    xSemaphoreGive(s_gate);
    /* Without this the caller would wait for a host that never comes up. */
    media_remote_status_t status;
    for (int i = 0; i < 300; ++i) {
        media_remote_get(&status);
        if (status.state != MEDIA_REMOTE_STARTING) return ESP_OK;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    ESP_LOGE(TAG, "Bluetooth does not answer");
    media_remote_stop();
    return ESP_ERR_TIMEOUT;
}

void media_remote_stop(void)
{
    if (!s_gate) return;
    xSemaphoreTake(s_gate, portMAX_DELAY);
    const bool was_running = s_running;
    s_running = false;
    xSemaphoreGive(s_gate);
    if (!was_running) return;
    const int stopped = nimble_port_stop();
    /* It only fails if the host never started, which means that its task does not exist. */
    if (stopped != 0) ESP_LOGE(TAG, "Bluetooth was not running: %d", stopped);
    ble_npl_callout_deinit(&s_ams_retry);
    ble_npl_callout_deinit(&s_advertise_retry);
    ble_npl_callout_deinit(&s_handshake_limit);
    ble_npl_event_deinit(&s_command_event);
    nimble_port_deinit();
    portENTER_CRITICAL(&s_lock);
    memset(&s_status, 0, sizeof(s_status));
    portEXIT_CRITICAL(&s_lock);
}

void media_remote_send(media_remote_command_t command)
{
    if (!s_gate) return;
    xSemaphoreTake(s_gate, portMAX_DELAY);
    if (s_running) {
        atomic_fetch_or(&s_commands, 1u << command);
        ble_npl_eventq_put(nimble_port_get_dflt_eventq(), &s_command_event);
    }
    xSemaphoreGive(s_gate);
}

void media_remote_get(media_remote_status_t *status)
{
    portENTER_CRITICAL(&s_lock);
    *status = s_status;
    portEXIT_CRITICAL(&s_lock);
}

void media_remote_set_battery(uint8_t percent)
{
    atomic_store(&s_battery, percent);
}
