#include "wallpaper.hpp"
#include "wallpaper_rules.h"
#include "assets_storage.hpp"
#include "bsp/esp-bsp.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include <cstdio>
#include <cstring>
#include <sys/stat.h>

// Changes run one at a time on a short-lived task with an internal stack, because
// flash writes need one. It holds the display lock only for LVGL calls and for
// changing pixels that LVGL can see, never during flash access.
namespace {
constexpr const char *TAG="wallpaper";
constexpr const char *PHOTO_PATH="/assets/wallpaper.rgb565";
constexpr size_t PIXELS=WALLPAPER_SIZE*WALLPAPER_SIZE, BYTES=PIXELS*sizeof(uint16_t);

portMUX_TYPE mutex=portMUX_INITIALIZER_UNLOCKED;
wallpaper_state_t state={};
lv_obj_t *screen;
uint16_t *shown_pixels;
lv_image_dsc_t image;
// Arguments of the running job.
uint8_t requested_id;
uint16_t *new_photo;

struct DisplayLock {
    DisplayLock() { bsp_display_lock(0); }
    ~DisplayLock() { bsp_display_unlock(); }
    DisplayLock(const DisplayLock &)=delete;
    DisplayLock &operator=(const DisplayLock &)=delete;
};

uint16_t *alloc_pixels()
{
    return static_cast<uint16_t *>(heap_caps_aligned_alloc(16,BYTES,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
}

// The caller holds the display lock. Without a source the plain background shows.
void set_source(const lv_image_dsc_t *source)
{
    lv_obj_set_style_bg_image_src(screen,source,0);
    lv_image_cache_drop(&image);
    lv_obj_invalidate(screen);
}

esp_err_t load_photo()
{
    const esp_err_t mounted=assets_storage::mount();
    if (mounted!=ESP_OK) return mounted;
    assets_storage::recover(PHOTO_PATH);
    struct stat info={};
    if (stat(PHOTO_PATH,&info)!=0) return ESP_ERR_NOT_FOUND;
    if (info.st_size!=static_cast<off_t>(BYTES)) return ESP_ERR_INVALID_SIZE;
    FILE *file=fopen(PHOTO_PATH,"rb");
    if (!file) return ESP_FAIL;
    const bool complete=fread(shown_pixels,1,BYTES,file)==BYTES;
    fclose(file);
    return complete ? ESP_OK : ESP_FAIL;
}

// Fills the shown buffer. The source must be unset.
esp_err_t draw(uint8_t id)
{
    if (id==WALLPAPER_PHOTO) return load_photo();
    wallpaper_rules_render(id,shown_pixels,WALLPAPER_SIZE);
    return ESP_OK;
}

// Draws the wanted picture, or the first one if that fails, and returns what is in the buffer.
uint8_t draw_or_default(uint8_t id, esp_err_t *error)
{
    *error=draw(id);
    if (*error==ESP_OK) return id;
    ESP_LOGW(TAG,"Picture %u unavailable: %s",id,esp_err_to_name(*error));
    wallpaper_rules_render(0,shown_pixels,WALLPAPER_SIZE);
    return 0;
}

esp_err_t save_choice(uint8_t id)
{
    nvs_handle_t nvs;
    esp_err_t ret=nvs_open("ui_settings",NVS_READWRITE,&nvs);
    if (ret!=ESP_OK) return ret;
    ret=nvs_set_u8(nvs,"wallpaper",id);
    if (ret==ESP_OK && id==WALLPAPER_PHOTO) ret=nvs_set_u8(nvs,"wall_photo",1);
    if (ret==ESP_OK) ret=nvs_commit(nvs);
    nvs_close(nvs);
    return ret;
}

void publish(uint8_t selected, esp_err_t error)
{
    portENTER_CRITICAL(&mutex);
    state.selected=selected;
    state.error=error;
    if (selected==WALLPAPER_PHOTO) state.has_photo=true;
    portEXIT_CRITICAL(&mutex);
}

// The saved choice stays as it is, even when its picture cannot be shown.
void load_saved_job()
{
    uint8_t choice=0, has_photo=0;
    nvs_handle_t nvs;
    if (nvs_open("ui_settings",NVS_READONLY,&nvs)==ESP_OK) {
        nvs_get_u8(nvs,"wallpaper",&choice);
        nvs_get_u8(nvs,"wall_photo",&has_photo);
        nvs_close(nvs);
    }
    portENTER_CRITICAL(&mutex);
    state.has_photo=has_photo==1;
    portEXIT_CRITICAL(&mutex);
    if (choice>WALLPAPER_PHOTO || (choice==WALLPAPER_PHOTO && has_photo!=1)) choice=0;
    esp_err_t error;
    const uint8_t drawn=draw_or_default(choice,&error);
    {
        DisplayLock lock;
        set_source(&image);
    }
    publish(drawn,error);
}

void choose_job()
{
    const uint8_t previous=wallpaper_state().selected;
    {
        DisplayLock lock;
        set_source(nullptr);
    }
    uint8_t selected=requested_id;
    esp_err_t error=draw(selected);
    if (error==ESP_OK) error=save_choice(selected);
    if (error!=ESP_OK) {
        ESP_LOGW(TAG,"Picture %u not chosen: %s",requested_id,esp_err_to_name(error));
        esp_err_t ignored;
        selected=draw_or_default(previous,&ignored);
    }
    {
        DisplayLock lock;
        set_source(&image);
    }
    publish(selected,error);
}

// The old wallpaper stays on screen until the new photo is saved.
void save_photo_job()
{
    wallpaper_rules_dim(new_photo,PIXELS);
    esp_err_t error=assets_storage::mount();
    if (error==ESP_OK && !assets_storage::replace_file(PHOTO_PATH,new_photo,BYTES)) error=ESP_FAIL;
    if (error==ESP_OK) error=save_choice(WALLPAPER_PHOTO);
    if (error==ESP_OK) {
        DisplayLock lock;
        memcpy(shown_pixels,new_photo,BYTES);
        set_source(&image);
    } else {
        ESP_LOGW(TAG,"Photo not saved: %s",esp_err_to_name(error));
    }
    heap_caps_free(new_photo);
    new_photo=nullptr;
    publish(error==ESP_OK ? WALLPAPER_PHOTO : wallpaper_state().selected,error);
}

void release(esp_err_t error)
{
    portENTER_CRITICAL(&mutex);
    state.busy=false;
    state.error=error;
    portEXIT_CRITICAL(&mutex);
}

// Makes the caller the only one allowed to start a job.
bool claim()
{
    portENTER_CRITICAL(&mutex);
    const bool granted=screen && !state.busy;
    if (granted) state.busy=true;
    portEXIT_CRITICAL(&mutex);
    return granted;
}

void run_job(void *job)
{
    const int64_t begin=esp_timer_get_time();
    reinterpret_cast<void (*)()>(job)();
    ESP_LOGI(TAG,"Done in %lld ms, %u bytes of stack unused",(esp_timer_get_time()-begin)/1000,
             static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
    portENTER_CRITICAL(&mutex);
    state.busy=false;
    portEXIT_CRITICAL(&mutex);
    vTaskDelete(nullptr);
}

// The caller has claimed the worker.
bool start_job(void (*job)())
{
    if (xTaskCreate(run_job,"wallpaper",6144,reinterpret_cast<void *>(job),2,nullptr)==pdPASS) return true;
    release(ESP_ERR_NO_MEM);
    return false;
}
}

bool wallpaper_start(lv_obj_t *screen_object)
{
    if (screen || !screen_object) return false;
    shown_pixels=alloc_pixels();
    if (!shown_pixels) return false;
    image.header.magic=LV_IMAGE_HEADER_MAGIC;
    image.header.cf=LV_COLOR_FORMAT_RGB565;
    image.header.w=WALLPAPER_SIZE;
    image.header.h=WALLPAPER_SIZE;
    image.header.stride=WALLPAPER_SIZE*sizeof(uint16_t);
    image.data_size=BYTES;
    image.data=reinterpret_cast<uint8_t *>(shown_pixels);
    screen=screen_object;
    return claim() && start_job(load_saved_job);
}

wallpaper_state_t wallpaper_state()
{
    portENTER_CRITICAL(&mutex);
    const wallpaper_state_t copy=state;
    portEXIT_CRITICAL(&mutex);
    return copy;
}

bool wallpaper_choose(uint8_t id)
{
    if (id>WALLPAPER_PHOTO || (id==WALLPAPER_PHOTO && !wallpaper_state().has_photo)) return false;
    if (!claim()) return false;
    requested_id=id;
    return start_job(choose_job);
}

bool wallpaper_set_photo(const uint16_t *pixels)
{
    if (!pixels || !claim()) return false;
    new_photo=alloc_pixels();
    if (!new_photo) { release(ESP_ERR_NO_MEM); return false; }
    memcpy(new_photo,pixels,BYTES);
    if (start_job(save_photo_job)) return true;
    heap_caps_free(new_photo);
    new_photo=nullptr;
    return false;
}

void wallpaper_preview(uint8_t id, uint16_t *pixels, int size)
{
    wallpaper_rules_render(id,pixels,size);
}
