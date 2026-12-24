// The dictation screen, opened by a double press of BOOT.
#pragma once
#include "systems/phone/esp_brookesia_phone.hpp"
#include "app_support.hpp"
#include "ui_text.h"
#include "esp_err.h"
#include <atomic>

namespace esp_brookesia::apps {
// Records the microphone into RAM and hands the recording to local_ai_process().
// Installed like any app, but without a desktop icon.
class Assistant final : public systems::phone::App, private AppWorker {
public:
    static Assistant *requestInstance();
    ~Assistant() override;
    // Brings the screen to the front; does nothing if it is there. LVGL task.
    void open();
    // True while the microphone records, or is about to.
    bool listening() const;
    // Ends a playback and releases the speaker. LVGL task.
    void stopPlayback();
protected:
    bool init() override { return true; }
    bool run() override;
    bool back() override;
    bool close() override;
    bool deinit() override { return close(); }
    bool pause() override;
    bool resume() override;
private:
    enum class State { Idle, Starting, Listening, Done, Playing, Failed };
    Assistant();
    static Assistant *instance_;
    static void poll(lv_timer_t *timer);
    static void backEvent(lv_event_t *event);
    static void tapEvent(lv_event_t *event);
    static void circleEvent(lv_event_t *event);
    static void againEvent(lv_event_t *event);
    static void bootPressed(void *context);
    void createScreen();
    void startRecording();
    void startPlayback();
    void startWorker();
    void finish();
    void discard();
    void refresh();
    void work() override;
    esp_err_t acquireAudio();
    esp_err_t record(int16_t *block);
    esp_err_t play(int16_t *block);
    void deliver();
    void fail(ui_text_id_t message, esp_err_t code);

    std::atomic<State> state_{State::Idle};
    std::atomic<bool> finish_{false}, ai_connected_{false};
    std::atomic<int> level_{0};
    std::atomic<uint32_t> count_{0};
    std::atomic<ui_text_id_t> error_{TXT_SET_NO_AUDIO};
    int16_t *recording_ = nullptr;
    int previous_ = 0; // the app that was in front when the screen opened
    lv_obj_t *root_ = nullptr, *title_ = nullptr, *circle_ = nullptr, *symbol_ = nullptr;
    lv_obj_t *time_ = nullptr, *hint_ = nullptr, *again_ = nullptr;
    lv_timer_t *timer_ = nullptr;
};
}
