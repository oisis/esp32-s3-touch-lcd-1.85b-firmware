// Sleep of the board: pin levels, the pins that wake it, and switching off.
#include "bsp/esp-bsp.h"
#include "bsp/touch.h"
#include "bsp_board_internal.h"

#include <atomic>
#include "driver/rtc_io.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "bsp_1_85B";

// Light sleep isolates every pin that does not opt out; these must keep their level or function.
static constexpr gpio_num_t board_pins[] = {
    BSP_BUTTON_BOOT, BSP_TOUCH_RST, BSP_TOUCH_INT, BSP_LCD_BACKLIGHT, BSP_AUDIO_PA,
    BSP_LCD_CS, BSP_LCD_RST, BSP_LCD_SCLK, BSP_LCD_DATA0, BSP_LCD_DATA1, BSP_LCD_DATA2, BSP_LCD_DATA3,
    BSP_I2C_SDA, BSP_I2C_SCL, GPIO_NUM_6 /* RTC INT */,
    BSP_SD_CLK, BSP_SD_CMD, BSP_SD_D0, BSP_SD_D1, BSP_SD_D2, BSP_SD_D3,
    BSP_I2S_MCLK, BSP_I2S_BCLK, BSP_I2S_LRCLK, BSP_I2S_DOUT, BSP_I2S_DIN,
};
// Held high through deep sleep: a floating line would reset or select the panel or the touch chip.
static constexpr gpio_num_t held_pins[] = {BSP_LCD_RST, BSP_LCD_CS, BSP_TOUCH_RST};

static bsp_wake_cb_t wake_callback;
static std::atomic<bool> wake_armed;

void bsp_board_pins_init(void)
{
    // A wake from deep sleep leaves BOOT with the RTC and the held pins held.
    rtc_gpio_deinit(BSP_BUTTON_BOOT);
    for (gpio_num_t pin : held_pins) gpio_hold_dis(pin);
    for (gpio_num_t pin : board_pins) gpio_sleep_sel_dis(pin);
}

// A level interrupt repeats for as long as the level holds, so it runs only once.
static void wake_isr(void *arg)
{
    const auto pin = static_cast<gpio_num_t>(reinterpret_cast<intptr_t>(arg));
    gpio_intr_disable(pin);
    wake_callback(pin == BSP_TOUCH_INT);
}

// Idle task, interrupts off. The touch chip's pulse is over before the interrupts run after light
// sleep, and a level interrupt keeps no trace of it. BOOT stays down long enough for its own.
static esp_err_t light_sleep_over(int64_t slept_us, void *)
{
    // Without a sleep the cause is that of an earlier one.
    if (slept_us > 0 && wake_armed && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO &&
        gpio_get_level(BSP_BUTTON_BOOT)) wake_callback(true);
    return ESP_OK;
}

static void take_pin(gpio_num_t pin)
{
    gpio_intr_disable(pin);
    ESP_ERROR_CHECK_WITHOUT_ABORT(gpio_isr_handler_add(pin, wake_isr, reinterpret_cast<void *>(pin)));
    gpio_intr_disable(pin);
    ESP_ERROR_CHECK_WITHOUT_ABORT(gpio_wakeup_enable(pin, GPIO_INTR_LOW_LEVEL));
}

static void release_pin(gpio_num_t pin, gpio_int_type_t type)
{
    gpio_isr_handler_remove(pin);
    gpio_wakeup_disable(pin);
    gpio_sleep_sel_dis(pin); // disabling the wake-up hands the pin back to the isolation
    gpio_set_intr_type(pin, type);
}

void bsp_wake_rearm(void)
{
    if (!wake_armed) return;
    gpio_intr_enable(BSP_BUTTON_BOOT);
    if (bsp_touch_get_handle()) gpio_intr_enable(BSP_TOUCH_INT);
}

void bsp_wake_arm(bsp_wake_cb_t callback)
{
    if (wake_armed) return;
    static bool prepared;
    if (!prepared) {
        // The touch driver installs the interrupt service; without touch it is missing.
        if (!bsp_touch_get_handle()) gpio_install_isr_service(0);
        esp_pm_sleep_cbs_register_config_t callbacks = {};
        callbacks.exit_cb = light_sleep_over;
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_pm_light_sleep_register_cbs(&callbacks));
        prepared = true;
    }
    wake_callback = callback;
    take_pin(BSP_BUTTON_BOOT);
    if (bsp_touch_get_handle()) take_pin(BSP_TOUCH_INT);
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_sleep_enable_gpio_wakeup());
    wake_armed = true; // the interrupts stay off until the first rearm
}

void bsp_wake_disarm(void)
{
    if (!wake_armed) return;
    wake_armed = false;
    release_pin(BSP_BUTTON_BOOT, GPIO_INTR_DISABLE);
    const esp_lcd_touch_handle_t touch = bsp_touch_get_handle();
    if (!touch) return;
    release_pin(BSP_TOUCH_INT, GPIO_INTR_NEGEDGE);
    // The touch driver's own handler, added the way its driver adds it.
    if (touch->config.interrupt_callback) {
        ESP_ERROR_CHECK_WITHOUT_ABORT(gpio_isr_handler_add(BSP_TOUCH_INT,
            reinterpret_cast<gpio_isr_t>(touch->config.interrupt_callback), touch));
    }
}

void bsp_deep_sleep(void)
{
    for (gpio_num_t pin : held_pins) gpio_hold_en(pin);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    // BOOT has an external pull-up, so nothing has to stay powered for it.
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_sleep_enable_ext1_wakeup_io(1ULL << BSP_BUTTON_BOOT, ESP_EXT1_WAKEUP_ANY_LOW));
    esp_deep_sleep_start();
}

void bsp_power_off(void)
{
    bsp_wake_disarm();
    ESP_ERROR_CHECK_WITHOUT_ABORT(bsp_display_sleep(true));
    const esp_err_t ret = bsp_sdcard_unmount();
    if (ret != ESP_OK) ESP_LOGW(TAG, "SD card stays mounted: %s", esp_err_to_name(ret));
    bsp_imu_power_down();
    bsp_audio_deinit(); // closes the codecs
    // A button that is still down would wake the board at once.
    for (unsigned released = 0; released < 5; vTaskDelay(pdMS_TO_TICKS(10)))
        released = gpio_get_level(BSP_BUTTON_BOOT) ? released + 1 : 0;
    bsp_deep_sleep();
}
