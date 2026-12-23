// Modified from the Waveshare factory application; see NOTICE.
#include "weather_service.h"
#include "weather_body.h"
#include "regions.h"
#include "ui_text.h"
#include "wifi_manager.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BODY_LIMIT 16384
#define URL_LIMIT 512
#define REFRESH_US (900LL*1000000)
#define RETRY_FIRST_US (30LL*1000000)
#define PLACE_NAMESPACE "weather"
#define PLACE_KEY "place"
#define PLACE_VERSION 1

typedef struct {
    uint8_t version;
    weather_place_t place;
} stored_place_t;

static const char *TAG="weather";
static TaskHandle_t worker;

/* Everything below is shared with the UI and guarded by data_lock. */
static portMUX_TYPE data_lock=portMUX_INITIALIZER_UNLOCKED;
static weather_snapshot_t snapshot;
static weather_place_t place;
static uint32_t place_version; /* 0: no place yet */
static bool place_chosen;      /* by the user; otherwise it follows the time zone */
static bool save_wanted, refresh_wanted;
static weather_search_t search;
static char search_text[33];
static uint32_t search_version;
static bool search_wanted;

typedef struct { esp_http_client_handle_t client; int64_t deadline; } http_reader_t;
static int read_http(void *context,char *buffer,size_t length) { return esp_http_client_read(((http_reader_t *)context)->client,buffer,(int)length); }
static bool complete_http(void *context) { return esp_http_client_is_complete_data_received(((http_reader_t *)context)->client); }
static bool expired_http(void *context) { return esp_timer_get_time()>=((http_reader_t *)context)->deadline; }

typedef enum { HTTP_OK, HTTP_NO_CLIENT, HTTP_FAILED } http_result_t;

/* body holds BODY_LIMIT+1 bytes. status is the HTTP status, or 0 without an answer. */
static http_result_t http_get(const char *url,char *body,size_t *length,int *status)
{
    *length=0;
    *status=0;
    int64_t started=esp_timer_get_time();
    const esp_http_client_config_t config={
        .url=url,.timeout_ms=10000,.buffer_size=1024,.buffer_size_tx=1024,
        .disable_auto_redirect=true,
        .crt_bundle_attach=esp_crt_bundle_attach,
        .user_agent="ws185b-firmware"
    };
    esp_http_client_handle_t client=esp_http_client_init(&config);
    if (!client) return HTTP_NO_CLIENT;
    const char *stage="connect";
    esp_err_t result=esp_http_client_open(client,0);
    if (result==ESP_OK) {
        stage="headers";
        if (esp_http_client_fetch_headers(client)<0) result=ESP_FAIL;
    }
    *status=esp_http_client_get_status_code(client);
    http_reader_t context={.client=client,.deadline=started+20000000};
    const weather_body_reader_t reader={.context=&context,.read=read_http,.complete=complete_http,.expired=expired_http};
    if (result==ESP_OK && *status==200) {
        stage="body";
        if (weather_body_read(&reader,body,BODY_LIMIT+1,length)!=WEATHER_BODY_OK) result=ESP_FAIL;
    }
    bool success=result==ESP_OK && *status==200 && esp_http_client_is_complete_data_received(client);
    if (!success) {
        int socket_error=esp_http_client_get_errno(client);
        esp_err_t transport_error=esp_http_client_get_and_clear_last_tls_error(client,NULL,NULL);
        ESP_LOGW(TAG,"Request failed: stage=%s, result=%s, transport=%s, errno=%d, HTTP=%d, bytes=%u, elapsed=%lld ms",
                 stage,esp_err_to_name(result),esp_err_to_name(transport_error),socket_error,*status,
                 (unsigned)*length,(long long)((esp_timer_get_time()-started)/1000));
    }
    esp_http_client_cleanup(client);
    return success?HTTP_OK:HTTP_FAILED;
}

void weather_service_get_snapshot(weather_snapshot_t *out)
{
    if (!out) return;
    portENTER_CRITICAL(&data_lock); *out=snapshot; portEXIT_CRITICAL(&data_lock);
}

/* Drops what was fetched for an older place. */
static void publish(uint32_t version,weather_state_t state,const char *message,const weather_data_t *data)
{
    portENTER_CRITICAL(&data_lock);
    if (version==place_version) {
        snapshot.state=state;
        snprintf(snapshot.message,sizeof(snapshot.message),"%s",message);
        if (data) { snapshot.data=*data; snapshot.cached=true; ++snapshot.generation; }
    }
    portEXIT_CRITICAL(&data_lock);
}

/* Call with data_lock taken. */
static void replace_place(const weather_place_t *next)
{
    place=*next;
    ++place_version;
    memset(&snapshot.data,0,sizeof(snapshot.data));
    memcpy(snapshot.data.city,place.name,sizeof(snapshot.data.city));
    snapshot.cached=false;
    snapshot.state=WEATHER_LOADING;
    snapshot.message[0]=0;
    refresh_wanted=true;
}

void weather_service_set_place(const weather_place_t *next)
{
    if (!worker || !weather_place_valid(next)) return;
    portENTER_CRITICAL(&data_lock);
    replace_place(next);
    place_chosen=save_wanted=true;
    portEXIT_CRITICAL(&data_lock);
    xTaskNotifyGive(worker);
}

static void load_place(void)
{
    nvs_handle_t nvs;
    if (nvs_open(PLACE_NAMESPACE,NVS_READONLY,&nvs)!=ESP_OK) return;
    stored_place_t stored;
    size_t size=sizeof(stored);
    if (nvs_get_blob(nvs,PLACE_KEY,&stored,&size)==ESP_OK && size==sizeof(stored) &&
        stored.version==PLACE_VERSION && weather_place_valid(&stored.place)) {
        portENTER_CRITICAL(&data_lock);
        if (!place_chosen) { replace_place(&stored.place); place_chosen=true; }
        portEXIT_CRITICAL(&data_lock);
    }
    nvs_close(nvs);
}

/* A failed write keeps the choice until the next restart. */
static void save_place(void)
{
    stored_place_t stored={.version=PLACE_VERSION};
    portENTER_CRITICAL(&data_lock);
    bool wanted=save_wanted;
    save_wanted=false;
    stored.place=place;
    portEXIT_CRITICAL(&data_lock);
    if (!wanted) return;
    nvs_handle_t nvs;
    esp_err_t result=nvs_open(PLACE_NAMESPACE,NVS_READWRITE,&nvs);
    if (result==ESP_OK) {
        result=nvs_set_blob(nvs,PLACE_KEY,&stored,sizeof(stored));
        if (result==ESP_OK) result=nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (result!=ESP_OK) ESP_LOGW(TAG,"City not saved: %s",esp_err_to_name(result));
}

/* Without a chosen city, the one of the time zone is used; UTC has none. */
static void follow_time_zone(const region_t **followed)
{
    const region_t *region=region_current();
    if (region==*followed) return;
    *followed=region;
    weather_place_t next={.latitude=region->latitude,.longitude=region->longitude};
    if (region->id!=REGION_DEFAULT) snprintf(next.name,sizeof(next.name),"%s",region->city);
    portENTER_CRITICAL(&data_lock);
    if (!place_chosen) {
        replace_place(&next);
        if (!next.name[0]) snapshot.state=WEATHER_NO_PLACE;
    }
    portEXIT_CRITICAL(&data_lock);
}

static bool fetch_weather(const weather_place_t *target,uint32_t version)
{
    char url[URL_LIMIT];
    char *body=calloc(1,BODY_LIMIT+1);
    if (!body || !weather_forecast_url(url,sizeof(url),target)) {
        publish(version,WEATHER_ERROR,tr(TXT_WEATHER_ERR_MEMORY),NULL);
        free(body);
        return false;
    }
    size_t length;
    int status;
    bool success=false;
    ESP_LOGI(TAG,"Fetching weather");
    http_result_t result=http_get(url,body,&length,&status);
    if (result==HTTP_NO_CLIENT) {
        publish(version,WEATHER_ERROR,tr(TXT_WEATHER_ERR_CLIENT),NULL);
    } else if (result==HTTP_FAILED) {
        char message[64];
        if (status>0 && status!=200)
            snprintf(message,sizeof(message),tr(TXT_WEATHER_ERR_HTTP),status);
        else
            snprintf(message,sizeof(message),"%s",tr(TXT_WEATHER_ERR_DOWNLOAD));
        publish(version,WEATHER_ERROR,message,NULL);
    } else {
        weather_data_t data;
        success=weather_parse_json(body,length,target->name,&data);
        if (success) {
            publish(version,WEATHER_READY,"",&data);
            ESP_LOGI(TAG,"Weather updated, stack: %u bytes minimum free",(unsigned)uxTaskGetStackHighWaterMark(NULL));
        } else {
            publish(version,WEATHER_ERROR,tr(TXT_WEATHER_ERR_DATA),NULL);
        }
    }
    free(body);
    return success;
}

void weather_service_search(const char *text)
{
    portENTER_CRITICAL(&data_lock);
    snprintf(search_text,sizeof(search_text),"%s",text?text:"");
    search.state=worker?WEATHER_SEARCH_BUSY:WEATHER_SEARCH_ERROR;
    search.count=0;
    search_wanted=worker!=NULL;
    ++search_version;
    portEXIT_CRITICAL(&data_lock);
    if (worker) xTaskNotifyGive(worker);
}

void weather_service_cancel_search(void)
{
    portENTER_CRITICAL(&data_lock);
    search.state=WEATHER_SEARCH_IDLE;
    search.count=0;
    search_wanted=false;
    ++search_version;
    portEXIT_CRITICAL(&data_lock);
}

void weather_service_get_search(weather_search_t *out)
{
    if (!out) return;
    portENTER_CRITICAL(&data_lock); *out=search; portEXIT_CRITICAL(&data_lock);
}

/* Returns the number of places, or -1 when the search failed. */
static int fetch_places(const char *text,weather_place_t places[WEATHER_PLACES_MAX])
{
    if (!wifi_manager_is_connected()) return -1;
    char url[URL_LIMIT];
    char *body=calloc(1,BODY_LIMIT+1);
    size_t length;
    int status, count=-1;
    if (body && weather_search_url(url,sizeof(url),text,ui_lang()) &&
        http_get(url,body,&length,&status)==HTTP_OK)
        count=weather_parse_places(body,length,places);
    free(body);
    return count;
}

static void run_search(void)
{
    char text[sizeof(search_text)];
    portENTER_CRITICAL(&data_lock);
    bool wanted=search_wanted;
    search_wanted=false;
    uint32_t version=search_version;
    memcpy(text,search_text,sizeof(text));
    portEXIT_CRITICAL(&data_lock);
    if (!wanted) return;

    static weather_place_t found[WEATHER_PLACES_MAX]; /* too large for the stack next to TLS */
    int count=fetch_places(text,found);
    portENTER_CRITICAL(&data_lock);
    if (version==search_version) {
        search.state=count<0?WEATHER_SEARCH_ERROR:WEATHER_SEARCH_DONE;
        search.count=count<0?0:count;
        memcpy(search.places,found,(size_t)search.count*sizeof(found[0]));
    }
    portEXIT_CRITICAL(&data_lock);
}

static void weather_worker(void *arg)
{
    (void)arg;
    load_place();
    const region_t *followed=NULL;
    bool was_connected=false;
    int64_t next_fetch=0, retry=RETRY_FIRST_US;
    for (;;) {
        follow_time_zone(&followed);
        save_place();
        run_search();

        portENTER_CRITICAL(&data_lock);
        const weather_place_t target=place;
        const uint32_t version=place_version;
        bool refresh=refresh_wanted;
        refresh_wanted=false;
        portEXIT_CRITICAL(&data_lock);

        if (!target.name[0]) {
            publish(version,WEATHER_NO_PLACE,"",NULL);
        } else if (!wifi_manager_is_connected()) {
            publish(version,WEATHER_WAIT_NETWORK,"",NULL);
            was_connected=false;
        } else {
            if (!was_connected || refresh) { next_fetch=0; retry=RETRY_FIRST_US; }
            was_connected=true;
            if (esp_timer_get_time()>=next_fetch) {
                publish(version,WEATHER_LOADING,"",NULL);
                if (fetch_weather(&target,version)) {
                    next_fetch=esp_timer_get_time()+REFRESH_US;
                    retry=RETRY_FIRST_US;
                } else {
                    next_fetch=esp_timer_get_time()+retry;
                    retry=retry*2<REFRESH_US?retry*2:REFRESH_US;
                }
            }
        }
        ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(500));
    }
}

bool weather_service_start(void)
{
    if (worker) return true;
    return xTaskCreate(weather_worker,"s35_weather",8192,NULL,3,&worker)==pdPASS;
}

void weather_service_request_refresh(void)
{
    if (!worker) return;
    portENTER_CRITICAL(&data_lock); refresh_wanted=true; portEXIT_CRITICAL(&data_lock);
    xTaskNotifyGive(worker);
}
