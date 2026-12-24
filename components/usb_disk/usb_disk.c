// Disk mode (a separate start of the board) and the offer to enter it.
#include "usb_disk.h"
#include "usb_disk_rules.h"
#include "bsp/esp-bsp.h"
#include "driver/usb_serial_jtag.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_private/usb_phy.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "tinyusb_msc.h"
#include "ui_fonts.h"
#include "ui_text.h"
#include "ui_theme.h"
#include <stdatomic.h>

/* The style of Settings. */
#define THEMED(light, dark) (ui_theme_dark() ? (dark) : (light))
#define BACKGROUND THEMED(0xf3f6fb, 0x0f1524)
#define PANEL THEMED(0xffffff, 0x1d2638)
#define INK THEMED(0x1d2b42, 0xe8edf7)
#define ACCENT THEMED(0x376df6, 0x5585ff)
#define ACCENT_PRESSED THEMED(0x2555d5, 0x3f6ae0)
#define SECONDARY_PRESSED THEMED(0xe4ebf7, 0x2c3850)

#define REQUEST_MAGIC 0x55534444u

static const char *TAG = "usb_disk";

static RTC_NOINIT_ATTR uint32_t s_request;

/* Set by the USB callbacks, read by the screen timer. */
static atomic_bool s_attached, s_suspended, s_ejected;
static tinyusb_msc_storage_handle_t s_storage;
static bool s_usb_tried, s_usb_started, s_leaving;
static const char *s_failure;
static usb_disk_leave_t s_leave;
static lv_obj_t *s_status;

static usb_disk_prompt_t s_prompt;
static lv_obj_t *s_offer;

void usb_disk_enter(void)
{
    s_request = REQUEST_MAGIC;
    ESP_LOGI(TAG, "Restarting as a USB disk");
    esp_restart();
}

bool usb_disk_requested(void)
{
    const bool requested = esp_reset_reason() == ESP_RST_SW && s_request == REQUEST_MAGIC;
    s_request = 0;
    return requested;
}

/* ---- Widgets ---- */

static lv_obj_t *box(lv_obj_t *parent, int width, int height, uint32_t color)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, width, height);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, 14, 0);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

static lv_obj_t *label(lv_obj_t *parent, const char *text, int width, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_obj_set_width(obj, width);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(obj, text);
    return obj;
}

static lv_obj_t *button(lv_obj_t *parent, const char *text, int width, bool primary, lv_event_cb_t callback)
{
    lv_obj_t *obj = box(parent, width, 48, primary ? ACCENT : PANEL);
    lv_obj_set_style_bg_color(obj, lv_color_hex(primary ? ACCENT_PRESSED : SECONDARY_PRESSED), LV_STATE_PRESSED);
    lv_obj_add_event_cb(obj, callback, LV_EVENT_CLICKED, NULL);
    lv_obj_center(label(obj, text, width, ui_font_fitting(text, width - 12, 1), primary ? 0xffffff : INK));
    return obj;
}

static void set_text(lv_obj_t *obj, const char *text)
{
    if (lv_strcmp(lv_label_get_text(obj), text)) lv_label_set_text(obj, text);
}

/* ---- USB ---- */

static void usb_event(tinyusb_event_t *event, void *arg)
{
    (void)arg;
    switch (event->id) {
    case TINYUSB_EVENT_ATTACHED:
        atomic_store(&s_ejected, false);
        atomic_store(&s_suspended, false);
        atomic_store(&s_attached, true);
        break;
    case TINYUSB_EVENT_DETACHED: atomic_store(&s_attached, false); break;
    case TINYUSB_EVENT_SUSPENDED: atomic_store(&s_suspended, true); break;
    case TINYUSB_EVENT_RESUMED: atomic_store(&s_suspended, false); break;
    }
}

/* START STOP UNIT with "load or eject" set is the computer ejecting the disk or taking it back. */
void tud_msc_scsi_complete_cb(uint8_t lun, uint8_t const scsi_cmd[16])
{
    (void)lun;
    if (scsi_cmd[0] != SCSI_CMD_START_STOP_UNIT) return;
    const bool load_eject = scsi_cmd[4] & 0x02, start = scsi_cmd[4] & 0x01;
    if (load_eject) atomic_store(&s_ejected, !start);
}

static esp_err_t offer_card(sdmmc_card_t *card)
{
    /* auto_mount_off: the library never mounts the card, not even after an eject. */
    const tinyusb_msc_driver_config_t driver = {.user_flags.auto_mount_off = 1};
    esp_err_t ret = tinyusb_msc_install_driver(&driver);
    if (ret != ESP_OK) return ret;
    /* The card holds the user's files: it is never formatted. */
    const tinyusb_msc_storage_config_t storage = {
        .medium.card = card,
        .fat_fs = {
            .config = {.format_if_mount_failed = false, .max_files = 2},
            .do_not_format = true,
        },
        .mount_point = TINYUSB_MSC_STORAGE_MOUNT_USB,
    };
    ret = tinyusb_msc_new_storage_sdmmc(&storage, &s_storage);
    if (ret != ESP_OK) return ret;
    const tinyusb_config_t usb = TINYUSB_DEFAULT_CONFIG(usb_event);
    s_usb_tried = true;
    ret = tinyusb_driver_install(&usb);
    s_usb_started = ret == ESP_OK;
    return ret;
}

/* Returns the text of the error to show, or NULL. */
static const char *start_usb(void)
{
    sdmmc_card_t *card = NULL;
    esp_err_t ret = bsp_sdcard_lend(&card);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "No card: %s", esp_err_to_name(ret));
        return tr(TXT_DISK_NO_CARD);
    }
    ret = offer_card(card);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "USB disk: %s", esp_err_to_name(ret));
        return tr(TXT_DISK_FAILED);
    }
    return NULL;
}

/* ---- Leaving ---- */

static void log_failure(const char *step, esp_err_t ret)
{
    if (ret != ESP_OK) ESP_LOGW(TAG, "%s: %s", step, esp_err_to_name(ret));
}

/* Deleting writes out what is still buffered. */
static void delete_storage(void)
{
    if (!s_storage) return;
    esp_err_t ret = tinyusb_msc_delete_storage(s_storage);
    for (int i = 0; i < 30 && ret == ESP_ERR_INVALID_STATE; ++i) {
        vTaskDelay(pdMS_TO_TICKS(100));
        ret = tinyusb_msc_delete_storage(s_storage);
    }
    log_failure("Delete storage", ret);
}

/* The chip has one USB PHY: hand it back to the serial console. */
static void return_usb_port(void)
{
    const usb_phy_config_t config = {.controller = USB_PHY_CTRL_SERIAL_JTAG, .target = USB_PHY_TARGET_INT};
    usb_phy_handle_t phy;
    log_failure("Serial port", usb_new_phy(&config, &phy));
}

static void leave_task(void *arg)
{
    (void)arg;
    if (s_usb_started) tud_disconnect();
    delete_storage();
    if (s_usb_started) log_failure("Stop USB", tinyusb_driver_uninstall());
    if (s_usb_tried) {
        vTaskDelay(pdMS_TO_TICKS(200)); // the computer notices that the disk is gone
        return_usb_port();
    }
    esp_restart();
}

/* In a task of its own: writing out takes time and must not hold the display lock. */
static void leave(void)
{
    if (s_leaving) return;
    s_leaving = xTaskCreate(leave_task, "usb_disk_leave", 4096, NULL, 5, NULL) == pdPASS;
    if (!s_leaving) ESP_LOGE(TAG, "No memory to leave disk mode");
}

/* ---- Disk screen ---- */

static void show_status(usb_disk_status_t status)
{
    if (usb_disk_leave_asking(&s_leave, lv_tick_get())) set_text(s_status, tr(TXT_DISK_EJECT_FIRST));
    else if (s_failure) set_text(s_status, s_failure);
    else set_text(s_status, tr(status == USB_DISK_ACTIVE ? TXT_DISK_ACTIVE : TXT_DISK_WAITING));
}

static void disk_tick(lv_timer_t *timer)
{
    (void)timer;
    const usb_disk_link_t link = {
        .attached = atomic_load(&s_attached),
        .suspended = atomic_load(&s_suspended),
        .ejected = atomic_load(&s_ejected),
    };
    const usb_disk_status_t status = usb_disk_leave_update(&s_leave, link, lv_tick_get());
    if (status == USB_DISK_LEAVE) leave();
    else show_status(status);
}

static void finish_clicked(lv_event_t *event)
{
    (void)event;
    if (usb_disk_leave_button(&s_leave, lv_tick_get())) leave();
    else set_text(s_status, tr(TXT_DISK_EJECT_FIRST));
}

static void build_screen(void)
{
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_align(label(screen, tr(TXT_DISK_TITLE), 200, &ui_font_20, INK), LV_ALIGN_TOP_MID, 0, 40);
    lv_obj_align(label(screen, LV_SYMBOL_SD_CARD, 60, &lv_font_montserrat_32, ACCENT), LV_ALIGN_TOP_MID, 0, 74);
    s_status = label(screen, "", 260, &ui_font_16, INK);
    lv_obj_align(s_status, LV_ALIGN_CENTER, 0, 4);
    lv_obj_align(button(screen, tr(TXT_DISK_FINISH), 160, true, finish_clicked), LV_ALIGN_TOP_MID, 0, 262);
}

void usb_disk_run(void)
{
    /* Before the screen: Finish must not stop a start that is still running. */
    s_failure = start_usb();

    bsp_display_lock(0);
    usb_disk_leave_init(&s_leave, lv_tick_get());
    build_screen();
    show_status(USB_DISK_WAITING);
    if (!lv_timer_create(disk_tick, 200, NULL)) {
        ESP_LOGE(TAG, "Screen timer unavailable");
        leave();
    }
    bsp_display_unlock();
}

/* ---- Offer over the desktop ---- */

static void not_now_clicked(lv_event_t *event)
{
    (void)event;
    usb_disk_prompt_dismiss(&s_prompt);
    lv_obj_delete_async(s_offer);
    s_offer = NULL;
}

static void show_clicked(lv_event_t *event)
{
    (void)event;
    if (bsp_sdcard_in_use()) return; /* the next tick removes the offer */
    usb_disk_enter();
}

static lv_obj_t *build_offer(void)
{
    /* The dimmed backdrop keeps touches away from the desktop. */
    lv_obj_t *backdrop = box(lv_layer_top(), LV_PCT(100), LV_PCT(100), 0x000000);
    lv_obj_set_style_radius(backdrop, 0, 0);
    lv_obj_set_style_bg_opa(backdrop, LV_OPA_50, 0);
    lv_obj_t *card = box(backdrop, 280, 200, BACKGROUND);
    lv_obj_center(card);
    lv_obj_t *text = label(card, tr(TXT_DISK_PROMPT), 240, &ui_font_16, INK);
    lv_obj_align(text, LV_ALIGN_CENTER, 0, -32);
    lv_obj_align(button(card, tr(TXT_DISK_NOT_NOW), 120, false, not_now_clicked), LV_ALIGN_BOTTOM_LEFT, 14, -16);
    lv_obj_align(button(card, tr(TXT_DISK_SHOW), 120, true, show_clicked), LV_ALIGN_BOTTOM_RIGHT, -14, -16);
    return backdrop;
}

static void prompt_tick(lv_timer_t *timer)
{
    (void)timer;
    const bool card_ready = bsp_get_init_status()->sdcard == ESP_OK && !bsp_sdcard_in_use();
    const bool visible =
        usb_disk_prompt_update(&s_prompt, usb_serial_jtag_is_connected(), card_ready, lv_tick_get());
    if (visible && !s_offer) s_offer = build_offer();
    else if (!visible && s_offer) {
        lv_obj_delete(s_offer);
        s_offer = NULL;
    }
}

bool usb_disk_prompt_shown(void)
{
    return s_offer != NULL;
}

bool usb_disk_prompt_start(void)
{
    usb_disk_prompt_init(&s_prompt, esp_reset_reason() == ESP_RST_POWERON, lv_tick_get());
    return lv_timer_create(prompt_tick, 500, NULL) != NULL;
}
