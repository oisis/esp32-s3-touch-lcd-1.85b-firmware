// Modified from the Waveshare factory application; see NOTICE.
/* One worker owns the station connection and read-only scans.
 * It connects the saved network and stops the radio when that keeps failing or
 * without one; a scan or a join starts it again. */
#include "wifi_manager.h"
#include "regions.h"
#include "usb_time.h"
#include "bsp/esp-bsp.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Google allows its public NTP service in products. The pool.ntp.org names must not be a
 * default in published firmware: https://www.ntppool.org/vendors.html */
#define TIME_SERVER "time.google.com"
#define CONNECTED_BIT BIT0
#define SCAN_DONE_BIT BIT1
#define SCAN_FAILED_BIT BIT2
#define ASSOCIATED_BIT BIT3
#define SNTP_RETRY_US (10LL * 1000000)
/* The first attempts at the saved network often fail right after a restart. */
#define QUICK_RETRY_US 1000000LL
#define QUICK_RETRIES 5
#define JOIN_ASSOCIATE_US (20LL * 1000000)
#define JOIN_ADDRESS_US (15LL * 1000000)
#define JOIN_RETRY_US 500000LL
/* Shortest time between RTC writes, so that a flood of time lines cannot hammer I2C. */
#define RTC_WRITE_GAP_US (10LL * 1000000)
#define DRIVER_TRIES 5
#define DRIVER_WAIT_MS 100

static const char *TAG="s35_wifi";
typedef enum { COMMAND_SCAN, COMMAND_JOIN, COMMAND_FORGET, COMMAND_SET_TIME } command_t;
typedef struct { uint8_t reason; char ssid[33]; } disconnect_t;
static QueueHandle_t commands;
static QueueHandle_t disconnects;
static EventGroupHandle_t events;
static portMUX_TYPE snapshot_lock=portMUX_INITIALIZER_UNLOCKED;
static wifi_manager_snapshot_t snapshot;
static wifi_scan_snapshot_t scan_snapshot;
/* Password on its way from the UI to the worker; guarded by snapshot_lock. */
static wifi_credentials_t pending_join;
/* join_id the UI asked to cancel; guarded by snapshot_lock. */
static uint32_t cancelled_join_id;
/* Shared with the SNTP callback. Retain validity while the system runs offline. */
static bool time_synchronized;
static bool time_restored_from_rtc;
static bool time_from_computer;
/* Computer time minus esp_timer at its arrival, so waiting for the worker
 * costs no accuracy; guarded by snapshot_lock. */
static int64_t computer_time_offset_us;
static bool computer_time_pending; /* COMMAND_SET_TIME is queued */
static uint32_t rtc_sync_generation;
static void (*radio_stop_hook)(void);

/* Owned by the worker task. view.ssid is the network the station is set to. */
static wifi_manager_snapshot_t view;
static wifi_credentials_t candidate; /* holds a password only while joining */
static wifi_join_failures_t join_failures;
static uint32_t active_join_id;
static bool joining, join_had_failure, driver_configured, scan_active;
static int64_t associate_deadline, address_deadline, join_retry_at;
static int64_t scan_deadline, quick_retry_at;
static int quick_retries; /* used since the network was set or lost */
static wifi_attempts_t attempts;

static void wipe(void *secret, size_t length)
{
    volatile uint8_t *bytes=secret;
    while (length--) *bytes++=0;
}

/* The join fields are also written by the calling task, so they are kept. */
static void publish(void)
{
    portENTER_CRITICAL(&snapshot_lock);
    view.join_state=snapshot.join_state;
    view.join_error=snapshot.join_error;
    view.join_id=snapshot.join_id;
    memcpy(view.join_ssid,snapshot.join_ssid,sizeof(view.join_ssid));
    view.join_saved=snapshot.join_saved;
    snapshot=view;
    portEXIT_CRITICAL(&snapshot_lock);
}

static void set_join_state(wifi_join_state_t state, wifi_join_error_t error)
{
    portENTER_CRITICAL(&snapshot_lock);
    snapshot.join_state=state;
    snapshot.join_error=error;
    portEXIT_CRITICAL(&snapshot_lock);
}

/* Call under snapshot_lock. */
static bool join_running(void)
{
    return snapshot.join_state==WIFI_JOIN_CONNECTING || snapshot.join_state==WIFI_JOIN_GETTING_IP;
}

void wifi_manager_get_snapshot(wifi_manager_snapshot_t *out)
{
    if (!out) return;
    portENTER_CRITICAL(&snapshot_lock);
    *out=snapshot;
    portEXIT_CRITICAL(&snapshot_lock);
}

bool wifi_manager_is_connected(void)
{
    wifi_manager_snapshot_t current;
    wifi_manager_get_snapshot(&current);
    // Disconnect events clear the bit immediately, before the worker publishes
    // its next snapshot. Reading cached state never queries an unassociated STA.
    return events && (xEventGroupGetBits(events)&CONNECTED_BIT) && current.connected;
}

bool wifi_manager_get_clock(wifi_clock_snapshot_t *out)
{
    if (!out) return false;
    memset(out,0,sizeof(*out));
    portENTER_CRITICAL(&snapshot_lock);
    out->source=time_synchronized?WIFI_CLOCK_NETWORK:
                time_from_computer?WIFI_CLOCK_COMPUTER:
                time_restored_from_rtc?WIFI_CLOCK_RTC:WIFI_CLOCK_UNSET;
    portEXIT_CRITICAL(&snapshot_lock);
    return out->source!=WIFI_CLOCK_UNSET && gettimeofday(&out->instant,NULL)==0 &&
           localtime_r(&out->instant.tv_sec,&out->local)!=NULL;
}

bool wifi_manager_get_local_time(struct tm *out)
{
    if (!out) return false;
    wifi_clock_snapshot_t clock;
    if (!wifi_manager_get_clock(&clock)) return false;
    *out=clock.local;
    return true;
}

/* The RTC holds UTC, so DST never makes it ambiguous.
 * Seed only at worker startup, before SNTP can run, never on app entry. */
static void restore_rtc_time(void)
{
    bsp_sensor_datetime_t rtc;
    esp_err_t result=bsp_rtc_get_datetime(&rtc);
    if (result!=ESP_OK) {
        ESP_LOGW(TAG,"RTC time unavailable; waiting for network time: %s",esp_err_to_name(result));
        return;
    }
    struct timeval now={.tv_sec=bsp_rtc_to_epoch(&rtc),.tv_usec=0};
    if (settimeofday(&now,NULL)!=0) return;
    portENTER_CRITICAL(&snapshot_lock);
    time_restored_from_rtc=true;
    portEXIT_CRITICAL(&snapshot_lock);
    ESP_LOGI(TAG,"System time restored from RTC (UTC): %04u-%02u-%02u %02u:%02u:%02u",
             rtc.year,rtc.month,rtc.day,rtc.hour,rtc.minute,rtc.second);
}

/* I2C stays on this internal-stack worker, never the GUI or SNTP callback.
 * Generations retain a correction that arrives during an in-flight RTC write. */
static void poll_rtc_writeback(void)
{
    static uint32_t completed_generation;
    static int64_t retry_at;
    portENTER_CRITICAL(&snapshot_lock);
    uint32_t generation=rtc_sync_generation;
    portEXIT_CRITICAL(&snapshot_lock);
    if (generation==completed_generation || esp_timer_get_time()<retry_at) return;
    wifi_clock_snapshot_t clock;
    struct tm utc;
    if (!wifi_manager_get_clock(&clock) || !gmtime_r(&clock.instant.tv_sec,&utc)) return;
    if (utc.tm_year<100 || utc.tm_year>199) {
        completed_generation=generation;
        ESP_LOGW(TAG,"Date outside RTC range (2000-2099); system time retained");
        return;
    }
    bsp_sensor_datetime_t rtc={.year=utc.tm_year+1900,.month=utc.tm_mon+1,
        .day=utc.tm_mday,.hour=utc.tm_hour,.minute=utc.tm_min,
        .second=utc.tm_sec,.weekday=utc.tm_wday};
    esp_err_t result=bsp_rtc_set_datetime(&rtc);
    if (result==ESP_ERR_INVALID_STATE) {
        result=bsp_rtc_init();
        if (result==ESP_OK) {
            /* Initialization may wait for the oscillator. Use fresh time. */
            if (!wifi_manager_get_clock(&clock) || !gmtime_r(&clock.instant.tv_sec,&utc)) return;
            rtc=(bsp_sensor_datetime_t){.year=utc.tm_year+1900,.month=utc.tm_mon+1,
                .day=utc.tm_mday,.hour=utc.tm_hour,.minute=utc.tm_min,
                .second=utc.tm_sec,.weekday=utc.tm_wday};
            result=bsp_rtc_set_datetime(&rtc);
        }
    }
    if (result==ESP_OK) {
        completed_generation=generation;
        retry_at=esp_timer_get_time()+RTC_WRITE_GAP_US;
        ESP_LOGI(TAG,"Time saved to RTC (UTC)");
    } else {
        retry_at=esp_timer_get_time()+30000000;
        ESP_LOGW(TAG,"RTC time writeback failed; retry in 30 s: %s",esp_err_to_name(result));
    }
}

static void time_sync_complete(struct timeval *tv)
{
    struct tm local;
    if (!tv || !localtime_r(&tv->tv_sec,&local)) return;
    portENTER_CRITICAL(&snapshot_lock);
    time_synchronized=true;
    ++rtc_sync_generation;
    portEXIT_CRITICAL(&snapshot_lock);
    ESP_LOGI(TAG,"SNTP synced, local time: %04d-%02d-%02d %02d:%02d:%02d",
             local.tm_year+1900,local.tm_mon+1,local.tm_mday,
             local.tm_hour,local.tm_min,local.tm_sec);
}

/* Network time wins: once SNTP has set the clock, a computer changes nothing,
 * and a later SNTP reply overrides the computer. Prints the answer it waits for. */
static void set_computer_time(void)
{
    portENTER_CRITICAL(&snapshot_lock);
    const bool synced=time_synchronized;
    const int64_t offset_us=computer_time_offset_us;
    computer_time_pending=false;
    portEXIT_CRITICAL(&snapshot_lock);
    if (synced) {
        printf("TIME NTP\n");
        return;
    }
    const int64_t now_us=offset_us+esp_timer_get_time();
    const struct timeval now={.tv_sec=now_us/1000000,.tv_usec=now_us%1000000};
    if (settimeofday(&now,NULL)!=0) {
        ESP_LOGW(TAG,"Set computer time failed");
        return;
    }
    portENTER_CRITICAL(&snapshot_lock);
    time_from_computer=true;
    ++rtc_sync_generation;
    portEXIT_CRITICAL(&snapshot_lock);
    printf("TIME OK\n");
}

/* Run on the existing Wi-Fi worker after STA receives an IP. The thread-safe
 * netif API schedules SNTP on lwIP; no wait for a reply, no GUI or RTC access. */
static void poll_time_sync(bool connected)
{
    static bool initialized, started_for_connection;
    static int64_t retry_at, next_pending_log;
    if (!connected) {
        started_for_connection=false;
        retry_at=0;
        return;
    }
    int64_t now=esp_timer_get_time();
    if (started_for_connection) {
        portENTER_CRITICAL(&snapshot_lock);
        bool synced=time_synchronized;
        portEXIT_CRITICAL(&snapshot_lock);
        if (!synced && now>=next_pending_log) {
            ESP_LOGW(TAG,"SNTP has not received a reply yet; retrying " TIME_SERVER " (UDP 123)");
            next_pending_log=now+60000000;
        }
        return;
    }
    if (now<retry_at) return;

    esp_err_t result;
    if (!initialized) {
        esp_sntp_config_t config=ESP_NETIF_SNTP_DEFAULT_CONFIG(TIME_SERVER);
        config.wait_for_sync=false;
        config.sync_cb=time_sync_complete;
        result=esp_netif_sntp_init(&config);
        initialized=result==ESP_OK;
    } else {
        result=esp_netif_sntp_start();
    }
    if (result==ESP_OK) {
        started_for_connection=true;
        next_pending_log=now+30000000;
        ESP_LOGI(TAG,"SNTP started: " TIME_SERVER " (waiting for reply)");
    } else {
        retry_at=now+SNTP_RETRY_US;
        ESP_LOGW(TAG,"SNTP start failed; retrying: %s",esp_err_to_name(result));
    }
}

static void set_message(const char *message)
{
    snprintf(view.message,sizeof(view.message),"%s",message);
    publish();
}

static bool save_credentials(const wifi_credentials_t *credentials)
{
    nvs_handle_t nvs;
    if (nvs_open("s35_wifi",NVS_READWRITE,&nvs)!=ESP_OK) return false;
    esp_err_t result=nvs_set_blob(nvs,"credentials",credentials,sizeof(*credentials));
    if (result==ESP_OK) result=nvs_commit(nvs);
    nvs_close(nvs);
    return result==ESP_OK;
}

static bool load_credentials(wifi_credentials_t *out)
{
    nvs_handle_t nvs;
    if (nvs_open("s35_wifi",NVS_READONLY,&nvs)!=ESP_OK) return false;
    wifi_credentials_t stored={0};
    size_t size=sizeof(stored);
    esp_err_t result=nvs_get_blob(nvs,"credentials",&stored,&size);
    nvs_close(nvs);
    const bool valid=result==ESP_OK && size==sizeof(stored) && wifi_credentials_valid(&stored);
    if (valid) *out=stored;
    wipe(&stored,sizeof(stored));
    return valid;
}

static bool erase_credentials(void)
{
    nvs_handle_t nvs;
    if (nvs_open("s35_wifi",NVS_READWRITE,&nvs)!=ESP_OK) return false;
    esp_err_t result=nvs_erase_key(nvs,"credentials");
    if (result==ESP_OK) result=nvs_commit(nvs);
    else if (result==ESP_ERR_NVS_NOT_FOUND) result=ESP_OK;
    nvs_close(nvs);
    return result==ESP_OK;
}

/* The removed setup hotspot left its password in NVS. */
static void erase_hotspot_password(void)
{
    nvs_handle_t nvs;
    if (nvs_open("s35_wifi",NVS_READWRITE,&nvs)!=ESP_OK) return;
    if (nvs_erase_key(nvs,"ap_password")==ESP_OK && nvs_commit(nvs)!=ESP_OK)
        ESP_LOGW(TAG,"Old hotspot password not erased");
    nvs_close(nvs);
}

static void network_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base==IP_EVENT && id==IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *ip=data;
        if (ip) {
            ESP_LOGI(TAG,"STA IP=" IPSTR ", gateway=" IPSTR,
                     IP2STR(&ip->ip_info.ip),IP2STR(&ip->ip_info.gw));
            esp_netif_dns_info_t dns;
            if (esp_netif_get_dns_info(ip->esp_netif,ESP_NETIF_DNS_MAIN,&dns)==ESP_OK &&
                dns.ip.type==ESP_IPADDR_TYPE_V4)
                ESP_LOGI(TAG,"STA DNS=" IPSTR,IP2STR(&dns.ip.u_addr.ip4));
        }
        /* An address queued by the previous link arrives while unassociated. */
        if (xEventGroupGetBits(events)&ASSOCIATED_BIT) xEventGroupSetBits(events,CONNECTED_BIT);
    }
    else if (base==IP_EVENT && id==IP_EVENT_STA_LOST_IP) xEventGroupClearBits(events,CONNECTED_BIT);
    else if (base==WIFI_EVENT && id==WIFI_EVENT_SCAN_DONE) {
        const wifi_event_sta_scan_done_t *scan=data;
        xEventGroupSetBits(events,SCAN_DONE_BIT | (scan && scan->status ? SCAN_FAILED_BIT : 0));
    }
    else if (base==WIFI_EVENT && id==WIFI_EVENT_STA_CONNECTED) xEventGroupSetBits(events,ASSOCIATED_BIT);
    else if (base==WIFI_EVENT && id==WIFI_EVENT_STA_STOP)
        xEventGroupClearBits(events,ASSOCIATED_BIT | CONNECTED_BIT);
    else if (base==WIFI_EVENT && id==WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(events,ASSOCIATED_BIT | CONNECTED_BIT);
        const wifi_event_sta_disconnected_t *disconnected=data;
        disconnect_t lost={.reason=disconnected->reason};
        memcpy(lost.ssid,disconnected->ssid,
               disconnected->ssid_len<sizeof(lost.ssid)?disconnected->ssid_len:sizeof(lost.ssid)-1);
        xQueueSend(disconnects,&lost,0);
    }
}

/* Drops the current link and lets its events drain, so that none of them is
 * taken for a result of the next connection. */
static void leave_network(void)
{
    esp_wifi_disconnect();
    int waits=0;
    do vTaskDelay(pdMS_TO_TICKS(DRIVER_WAIT_MS));
    while ((xEventGroupGetBits(events)&ASSOCIATED_BIT) && ++waits<10);
    xEventGroupClearBits(events,ASSOCIATED_BIT | CONNECTED_BIT);
    xQueueReset(disconnects);
}

/* Empty credentials clear the driver's copy of the previous network. */
static bool configure_station(const wifi_credentials_t *credentials)
{
    wifi_config_t config={0};
    memcpy(config.sta.ssid,credentials->ssid,strlen(credentials->ssid));
    memcpy(config.sta.password,credentials->password,strlen(credentials->password));
    config.sta.scan_method=WIFI_ALL_CHANNEL_SCAN;
    config.sta.sort_method=WIFI_CONNECT_AP_BY_SIGNAL;
    config.sta.threshold.authmode=credentials->password[0]?WIFI_AUTH_WPA2_PSK:WIFI_AUTH_OPEN;
    config.sta.sae_pwe_h2e=WPA3_SAE_PWE_BOTH;
    config.sta.pmf_cfg.capable=true;
    esp_err_t result=esp_wifi_set_config(WIFI_IF_STA,&config);
    for (int i=1;i<DRIVER_TRIES && result==ESP_ERR_WIFI_STATE;++i) {
        vTaskDelay(pdMS_TO_TICKS(DRIVER_WAIT_MS));
        result=esp_wifi_set_config(WIFI_IF_STA,&config);
    }
    wipe(&config,sizeof(config));
    if (result!=ESP_OK) ESP_LOGW(TAG,"Station configuration failed: %s",esp_err_to_name(result));
    return result==ESP_OK;
}

/* Switches the station to the network stored in NVS, or leaves it idle without one. */
static void use_saved_network(void)
{
    leave_network();
    wifi_credentials_t saved={0};
    const bool stored=load_credentials(&saved);
    driver_configured=configure_station(&saved);
    view.connected=false;
    view.connecting=stored && !view.radio_off;
    view.credentials_saved=stored;
    memcpy(view.ssid,saved.ssid,sizeof(view.ssid));
    memcpy(view.saved_ssid,saved.ssid,sizeof(view.saved_ssid));
    wipe(&saved,sizeof(saved));
    quick_retry_at=0;
    quick_retries=0;
    set_message(stored?"Connecting to Wi-Fi...":"Wi-Fi is not set up.");
}

static esp_err_t initialize_radio(void)
{
    esp_err_t result=bsp_get_init_status()->wifi;
    if (result!=ESP_OK) return result;
    result=esp_wifi_set_storage(WIFI_STORAGE_RAM);
    /* A named country is fixed. The world-safe "01" keeps 802.11d on, the ESP-IDF default, and only
     * scans channels 12 and 13 passively. */
    const char *country=region_current()->country;
    if (result==ESP_OK) result=esp_wifi_set_country_code(country,strcmp(country,"01")==0);
    if (result==ESP_OK) result=esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,network_event,NULL);
    if (result==ESP_OK) result=esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,network_event,NULL);
    if (result==ESP_OK) result=esp_event_handler_register(IP_EVENT,IP_EVENT_STA_LOST_IP,network_event,NULL);
    if (result==ESP_OK) result=esp_wifi_set_mode(WIFI_MODE_STA);
    if (result==ESP_OK) result=bsp_wifi_start();
    return result;
}

/* A scan or a join needs the radio; the saved network then gets a fresh set of attempts. */
static void wake_radio(void)
{
    attempts=(wifi_attempts_t){0};
    quick_retry_at=0;
    quick_retries=0;
    if (!view.radio_off) return;
    xQueueReset(disconnects); /* left over from the stop */
    const esp_err_t result=bsp_wifi_start();
    if (result!=ESP_OK) ESP_LOGW(TAG,"Wi-Fi start failed: %s",esp_err_to_name(result));
    view.radio_off=result!=ESP_OK;
    publish();
}

void wifi_manager_set_radio_stop_hook(void (*hook)(void))
{
    radio_stop_hook=hook;
}

static void stop_radio(void)
{
    if (radio_stop_hook) radio_stop_hook();
    leave_network(); /* so that the stop ends no link and no attempt */
    const esp_err_t result=esp_wifi_stop();
    if (result!=ESP_OK) ESP_LOGW(TAG,"Wi-Fi stop failed: %s",esp_err_to_name(result));
    /* The driver keeps a forgotten password until it takes the empty configuration. */
    if (!view.ssid[0] && !driver_configured) {
        const wifi_credentials_t none={0};
        driver_configured=configure_station(&none);
    }
    view.radio_off=true;
    view.connecting=false;
    set_message("Wi-Fi is off.");
    ESP_LOGI(TAG,"Wi-Fi off: %s",view.ssid[0]?"network unavailable":"no saved network");
}

void wifi_manager_get_scan_snapshot(wifi_scan_snapshot_t *out)
{
    if (!out) return;
    portENTER_CRITICAL(&snapshot_lock);
    *out=scan_snapshot;
    portEXIT_CRITICAL(&snapshot_lock);
}

static const char *auth_name(uint8_t auth_mode)
{
    switch (auth_mode) {
    case WIFI_AUTH_OPEN: return "OPEN";
    case WIFI_AUTH_WPA_PSK: return "WPA";
    case WIFI_AUTH_WPA2_PSK: return "WPA2";
    case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/WPA2";
    case WIFI_AUTH_WPA3_PSK: return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/WPA3";
    default: return "SEC";
    }
}

static bool auth_supported(wifi_auth_mode_t mode)
{
    switch (mode) {
    case WIFI_AUTH_OPEN:
    case WIFI_AUTH_WPA2_PSK:
    case WIFI_AUTH_WPA_WPA2_PSK:
    case WIFI_AUTH_WPA3_PSK:
    case WIFI_AUTH_WPA2_WPA3_PSK:
    case WIFI_AUTH_WPA3_EXT_PSK:
    case WIFI_AUTH_WPA3_EXT_PSK_MIXED_MODE:
        return true;
    default:
        return false;
    }
}

/* Names stay out of the log; the rest is enough to find a missing network. */
static void log_scan(uint16_t found, const wifi_scan_snapshot_t *result)
{
    ESP_LOGI(TAG,"Scan: %u access points, %u networks kept",found,(unsigned)result->count);
    for (size_t i=0;i<result->count;++i) {
        const wifi_network_t *network=&result->networks[i];
        ESP_LOGI(TAG,"Network: ssid_len=%u rssi=%d channel=%u auth=%s(%u)",
                 (unsigned)strlen(network->ssid),network->rssi,network->channel,
                 auth_name(network->auth_mode),network->auth_mode);
    }
}

static void finish_scan(esp_err_t error)
{
    static wifi_scan_snapshot_t result; /* too large for the worker stack */
    memset(&result,0,sizeof(result));
    uint16_t found=0;
    if (error==ESP_OK) error=esp_wifi_scan_get_ap_num(&found);
    for (uint16_t i=0;error==ESP_OK && i<found;++i) {
        /* Pop one driver record at a time: no large raw array, and no second
         * full copy of the driver list. */
        wifi_ap_record_t ap;
        error=esp_wifi_scan_get_ap_record(&ap);
        if (error!=ESP_OK) break;
        wifi_network_t record={.rssi=ap.rssi,.open=ap.authmode==WIFI_AUTH_OPEN,
            .supported=auth_supported(ap.authmode),.channel=ap.primary,.auth_mode=ap.authmode};
        memcpy(record.ssid,ap.ssid,sizeof(record.ssid)-1);
        result.count=wifi_rules_add_network(result.networks,result.count,&record);
    }
    if (error==ESP_OK) log_scan(found,&result);
    else {
        result.count=0;
        esp_wifi_clear_ap_list();
        ESP_LOGW(TAG,"Wi-Fi scan failed: %s",esp_err_to_name(error));
    }
    result.error=error;
    portENTER_CRITICAL(&snapshot_lock);
    result.revision=scan_snapshot.revision+1;
    scan_snapshot=result;
    portEXIT_CRITICAL(&snapshot_lock);
}

static void start_scan(void)
{
    wake_radio();
    /* A disconnected STA may still be trying to associate. Suspend retries
     * for the survey; an established connection stays up. */
    if (!view.connected) {
        esp_wifi_disconnect();
        view.connecting=false;
        publish();
        vTaskDelay(pdMS_TO_TICKS(DRIVER_WAIT_MS));
    }
    xEventGroupClearBits(events,SCAN_DONE_BIT | SCAN_FAILED_BIT);
    const wifi_scan_config_t config={
        .scan_type=WIFI_SCAN_TYPE_ACTIVE,
        .scan_time.active={.min=120,.max=300}
    };
    esp_err_t result=esp_wifi_scan_start(&config,false);
    for (int i=1;i<DRIVER_TRIES && result==ESP_ERR_WIFI_STATE;++i) {
        vTaskDelay(pdMS_TO_TICKS(DRIVER_WAIT_MS));
        result=esp_wifi_scan_start(&config,false);
    }
    scan_active=result==ESP_OK;
    scan_deadline=esp_timer_get_time()+15000000;
    if (!scan_active) finish_scan(result);
}

static void poll_scan(void)
{
    if (!scan_active) return;
    const int64_t now=esp_timer_get_time();
    if (!(xEventGroupGetBits(events)&SCAN_DONE_BIT) && now<scan_deadline) return;
    EventBits_t bits=xEventGroupClearBits(events,SCAN_DONE_BIT | SCAN_FAILED_BIT);
    bool done=(bits&SCAN_DONE_BIT)!=0;
    if (!done) esp_wifi_scan_stop();
    finish_scan(!done?ESP_ERR_TIMEOUT:(bits&SCAN_FAILED_BIT)?ESP_FAIL:ESP_OK);
    scan_active=false;
}

static void abort_scan(void)
{
    if (!scan_active) return;
    esp_wifi_scan_stop();
    finish_scan(ESP_ERR_INVALID_STATE);
    scan_active=false;
}

static void connect_candidate(void)
{
    if (!driver_configured) driver_configured=configure_station(&candidate);
    if (driver_configured && esp_wifi_connect()==ESP_OK) {
        join_retry_at=0; /* the driver reports how it ends */
        return;
    }
    join_had_failure=true;
    join_retry_at=esp_timer_get_time()+JOIN_RETRY_US;
}

static void start_join(void)
{
    abort_scan();
    portENTER_CRITICAL(&snapshot_lock);
    candidate=pending_join;
    wipe(&pending_join,sizeof(pending_join));
    active_join_id=snapshot.join_id; /* no newer join is accepted while this one runs */
    portEXIT_CRITICAL(&snapshot_lock);
    wake_radio();
    view.connected=false;
    view.connecting=true;
    memcpy(view.ssid,candidate.ssid,sizeof(view.ssid));
    set_message("Connecting to your Wi-Fi...");
    leave_network();
    joining=true;
    join_had_failure=false;
    join_failures=(wifi_join_failures_t){0};
    driver_configured=false;
    associate_deadline=esp_timer_get_time()+JOIN_ASSOCIATE_US;
    address_deadline=0;
    connect_candidate();
}

static void finish_join(void)
{
    wipe(&candidate,sizeof(candidate));
    joining=false;
}

static bool cancel_requested(void)
{
    portENTER_CRITICAL(&snapshot_lock);
    const bool cancelled=cancelled_join_id==active_join_id;
    portEXIT_CRITICAL(&snapshot_lock);
    return cancelled;
}

/* Returns to the saved network. A cancel accepted at any time before the final
 * state is set turns the failure into IDLE. */
static void abandon_join(wifi_join_error_t error)
{
    finish_join();
    use_saved_network();
    portENTER_CRITICAL(&snapshot_lock);
    const bool cancelled=cancelled_join_id==active_join_id;
    snapshot.join_state=cancelled?WIFI_JOIN_IDLE:WIFI_JOIN_FAILED;
    snapshot.join_error=cancelled?WIFI_JOIN_ERR_NONE:error;
    portEXIT_CRITICAL(&snapshot_lock);
}

static void fail_join(wifi_join_error_t error)
{
    ESP_LOGW(TAG,"Join failed: error %d",error);
    abandon_join(error);
}

static void complete_join(void)
{
    /* Last moment to cancel: from the write on the network counts as joined. */
    if (cancel_requested()) { abandon_join(WIFI_JOIN_ERR_NONE); return; }
    const bool saved=save_credentials(&candidate);
    finish_join();
    view.connected=true;
    view.connecting=false;
    if (saved) { /* otherwise NVS still holds the previous network, if any */
        view.credentials_saved=true;
        memcpy(view.saved_ssid,view.ssid,sizeof(view.saved_ssid));
    }
    set_message(saved?"Connected":"Connected; could not save Wi-Fi.");
    portENTER_CRITICAL(&snapshot_lock);
    snapshot.join_saved=saved;
    snapshot.join_state=WIFI_JOIN_OK;
    snapshot.join_error=WIFI_JOIN_ERR_NONE;
    portEXIT_CRITICAL(&snapshot_lock);
    ESP_LOGI(TAG,"Wi-Fi connected: ssid_len=%u; saved=%d",(unsigned)strlen(view.ssid),saved);
}

static void forget_network(void)
{
    abort_scan(); /* a scanning driver can refuse the empty configuration */
    if (joining) finish_join();
    const bool erased=erase_credentials();
    use_saved_network();
    if (!erased) set_message("Could not forget Wi-Fi.");
    portENTER_CRITICAL(&snapshot_lock);
    /* A join accepted after this request is still waiting in the queue. */
    if (!pending_join.ssid[0]) {
        snapshot.join_state=WIFI_JOIN_IDLE;
        snapshot.join_error=WIFI_JOIN_ERR_NONE;
    }
    portEXIT_CRITICAL(&snapshot_lock);
}

/* An address alone is not enough: it has to come from the wanted network. */
static bool address_from_target(void)
{
    if (!(xEventGroupGetBits(events)&CONNECTED_BIT)) return false;
    wifi_ap_record_t ap;
    return esp_wifi_sta_get_ap_info(&ap)==ESP_OK &&
           strncmp((const char *)ap.ssid,view.ssid,sizeof(ap.ssid))==0;
}

static void poll_join(void)
{
    const int64_t now=esp_timer_get_time();
    disconnect_t lost;
    while (xQueueReceive(disconnects,&lost,0)==pdTRUE) {
        if (lost.reason==WIFI_REASON_ASSOC_LEAVE ||
            (lost.ssid[0] && strcmp(lost.ssid,candidate.ssid))) continue;
        ESP_LOGW(TAG,"Join attempt ended: reason %u",lost.reason);
        const wifi_join_error_t error=wifi_rules_disconnect(&join_failures,lost.reason);
        if (error!=WIFI_JOIN_ERR_NONE) { fail_join(error); return; }
        join_had_failure=true;
        join_retry_at=now+JOIN_RETRY_US;
    }
    if (address_from_target()) { complete_join(); return; }

    const bool associated=(xEventGroupGetBits(events)&ASSOCIATED_BIT)!=0;
    if (associated && !address_deadline) {
        address_deadline=now+JOIN_ADDRESS_US;
        join_retry_at=0;
        set_join_state(WIFI_JOIN_GETTING_IP,WIFI_JOIN_ERR_NONE);
    } else if (!associated && address_deadline) {
        address_deadline=0; /* the association limit still counts from the start */
        set_join_state(WIFI_JOIN_CONNECTING,WIFI_JOIN_ERR_NONE);
    }

    if (address_deadline) {
        if (now>=address_deadline) fail_join(WIFI_JOIN_ERR_NO_IP);
    } else if (now>=associate_deadline) {
        fail_join(wifi_rules_timeout(&join_failures,join_had_failure));
    } else if (join_retry_at && now>=join_retry_at) connect_candidate();
}

/* A failed attempt is repeated soon, but only a few times in a row. */
static void poll_failed_attempts(int64_t now)
{
    disconnect_t lost;
    while (xQueueReceive(disconnects,&lost,0)==pdTRUE) {
        if (lost.reason==WIFI_REASON_ASSOC_LEAVE || view.connected || scan_active) continue;
        ESP_LOGW(TAG,"Not connected: reason %u",lost.reason);
        if (quick_retries>=QUICK_RETRIES) continue;
        ++quick_retries;
        quick_retry_at=now+QUICK_RETRY_US;
    }
}

/* Connects the saved network and gives the radio up when that does not work. */
static void poll_connection(void)
{
    const int64_t now=esp_timer_get_time();
    if (!view.connected && address_from_target()) {
        view.connected=true;
        view.connecting=false;
        set_message("Connected");
        ESP_LOGI(TAG,"Wi-Fi connected: ssid_len=%u; saved=%d",
                 (unsigned)strlen(view.ssid),view.credentials_saved);
    } else if (view.connected && !(xEventGroupGetBits(events)&CONNECTED_BIT)) {
        view.connected=false;
        view.connecting=true;
        quick_retries=0;
        set_message("Wi-Fi disconnected. Reconnecting...");
    }
    poll_failed_attempts(now);
    if (view.radio_off || scan_active) return;

    switch (wifi_rules_radio(&attempts,view.ssid[0]!=0,view.connected,now)) {
    case WIFI_RADIO_CONNECT:
        quick_retry_at=0;
        if (!driver_configured) use_saved_network();
        if (driver_configured) esp_wifi_connect();
        if (!view.connecting) { view.connecting=true; publish(); }
        break;
    case WIFI_RADIO_STOP: stop_radio(); break;
    case WIFI_RADIO_KEEP:
        if (!view.connected && quick_retry_at && now>=quick_retry_at) {
            quick_retry_at=0;
            esp_wifi_connect();
        }
        break;
    }
}

static void network_worker(void *arg)
{
    (void)arg;
    restore_rtc_time();
    erase_hotspot_password();
    set_message("Starting Wi-Fi...");
    esp_err_t result=initialize_radio();
    if (result!=ESP_OK) {
        ESP_LOGE(TAG,"Wi-Fi initialization failed: %s",esp_err_to_name(result));
        set_message("Wi-Fi startup failed. Restart device.");
        vTaskDelete(NULL); return;
    }
    view.ready=true;
    use_saved_network();

    for (;;) {
        command_t command;
        if (xQueueReceive(commands,&command,pdMS_TO_TICKS(250))==pdTRUE) {
            switch (command) {
            case COMMAND_SCAN: start_scan(); break;
            case COMMAND_JOIN: start_join(); break;
            case COMMAND_FORGET: forget_network(); break;
            case COMMAND_SET_TIME: set_computer_time(); break;
            }
        }
        poll_scan();
        if (!joining) poll_connection();
        else if (cancel_requested()) abandon_join(WIFI_JOIN_ERR_NONE);
        else poll_join();
        poll_time_sync(view.connected);
        poll_rtc_writeback();
    }
}

bool wifi_manager_init(void)
{
    if (commands) return true;
    /* The rule of the chosen city; SNTP and the RTC keep UTC. */
    if (setenv("TZ",region_current()->tz,1)!=0) {
        ESP_LOGE(TAG,"Set local timezone failed");
        return false;
    }
    tzset();
    commands=xQueueCreate(8,sizeof(command_t));
    disconnects=xQueueCreate(8,sizeof(disconnect_t));
    events=xEventGroupCreate();
    if (commands && disconnects && events && xTaskCreate(network_worker,"s35_wifi",6144,NULL,3,NULL)==pdPASS) {
        if (!usb_time_start()) ESP_LOGW(TAG,"Time over USB unavailable");
        return true;
    }
    if (commands) vQueueDelete(commands);
    if (disconnects) vQueueDelete(disconnects);
    if (events) vEventGroupDelete(events);
    commands=NULL; disconnects=NULL; events=NULL;
    return false;
}

static bool send_command(command_t command)
{
    return xQueueSend(commands,&command,0)==pdTRUE;
}

void wifi_manager_set_computer_time(int64_t unix_ms, int64_t received_us)
{
    portENTER_CRITICAL(&snapshot_lock);
    computer_time_offset_us=unix_ms*1000-received_us;
    const bool queued=computer_time_pending; /* the waiting command takes the newer time */
    computer_time_pending=true;
    portEXIT_CRITICAL(&snapshot_lock);
    if (queued || send_command(COMMAND_SET_TIME)) return;
    portENTER_CRITICAL(&snapshot_lock);
    computer_time_pending=false;
    portEXIT_CRITICAL(&snapshot_lock);
    ESP_LOGW(TAG,"Computer time dropped: queue full");
}

wifi_request_t wifi_manager_join(const wifi_credentials_t *credentials, uint32_t *join_id)
{
    if (!wifi_credentials_valid(credentials)) return WIFI_REQ_INVALID;
    portENTER_CRITICAL(&snapshot_lock);
    const wifi_request_t request=!snapshot.ready?WIFI_REQ_NOT_READY:
                                 join_running()?WIFI_REQ_BUSY:WIFI_REQ_OK;
    if (request==WIFI_REQ_OK) {
        /* Only the strings: bytes behind them must not reach NVS. */
        wipe(&pending_join,sizeof(pending_join));
        memcpy(pending_join.ssid,credentials->ssid,strlen(credentials->ssid));
        memcpy(pending_join.password,credentials->password,strlen(credentials->password));
        snapshot.join_state=WIFI_JOIN_CONNECTING;
        snapshot.join_error=WIFI_JOIN_ERR_NONE;
        snapshot.join_saved=false;
        ++snapshot.join_id;
        memcpy(snapshot.join_ssid,pending_join.ssid,sizeof(snapshot.join_ssid));
        if (join_id) *join_id=snapshot.join_id;
    }
    portEXIT_CRITICAL(&snapshot_lock);
    if (request!=WIFI_REQ_OK || send_command(COMMAND_JOIN)) return request;
    portENTER_CRITICAL(&snapshot_lock);
    wipe(&pending_join,sizeof(pending_join));
    snapshot.join_state=WIFI_JOIN_IDLE;
    portEXIT_CRITICAL(&snapshot_lock);
    return WIFI_REQ_BUSY;
}

void wifi_manager_cancel_join(void)
{
    portENTER_CRITICAL(&snapshot_lock);
    if (join_running()) cancelled_join_id=snapshot.join_id;
    portEXIT_CRITICAL(&snapshot_lock);
}

wifi_request_t wifi_manager_forget(void)
{
    portENTER_CRITICAL(&snapshot_lock);
    const bool ready=snapshot.ready;
    portEXIT_CRITICAL(&snapshot_lock);
    if (!ready) return WIFI_REQ_NOT_READY;
    return send_command(COMMAND_FORGET)?WIFI_REQ_OK:WIFI_REQ_BUSY;
}

wifi_request_t wifi_manager_request_scan(void)
{
    portENTER_CRITICAL(&snapshot_lock);
    const wifi_request_t request=!snapshot.ready?WIFI_REQ_NOT_READY:
                                 scan_snapshot.running || join_running()?WIFI_REQ_BUSY:WIFI_REQ_OK;
    if (request==WIFI_REQ_OK) {
        scan_snapshot.running=true;
        scan_snapshot.error=ESP_OK;
        scan_snapshot.count=0;
        ++scan_snapshot.revision;
    }
    portEXIT_CRITICAL(&snapshot_lock);
    if (request!=WIFI_REQ_OK || send_command(COMMAND_SCAN)) return request;
    portENTER_CRITICAL(&snapshot_lock);
    scan_snapshot.running=false;
    scan_snapshot.error=ESP_ERR_NO_MEM;
    ++scan_snapshot.revision;
    portEXIT_CRITICAL(&snapshot_lock);
    return WIFI_REQ_BUSY;
}
