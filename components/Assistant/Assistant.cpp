#include "Assistant.hpp"
#include "local_ai.hpp"
#include "bsp_board_extra.h"
#include "esp_log.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <new>

using Context = esp_brookesia::systems::base::Context;
using NavigateType = esp_brookesia::systems::base::Manager::NavigateType;
namespace {
constexpr const char *TAG = "assistant";
constexpr uint32_t RATE = 16000, SECONDS = 30, MAX_SAMPLES = RATE * SECONDS;
constexpr size_t RECORDING_BYTES = MAX_SAMPLES * sizeof(int16_t);
constexpr size_t BLOCK_FRAMES = 320, FRAME_BYTES = BSP_AUDIO_VOICE_CHANNELS * sizeof(int16_t);
constexpr size_t BLOCK_BYTES = BLOCK_FRAMES * FRAME_BYTES;
constexpr uint32_t IO_TIMEOUT_MS = 100, REFRESH_MS = 40;
constexpr int QUIET_DB = -50, LOUD_DB = -10, LEVEL_FALL = 5; // levels are 0..100
constexpr int CENTER_X = BSP_LCD_H_RES / 2, CIRCLE_Y = 150;
constexpr int CIRCLE_MIN = 60, CIRCLE_MAX = 140, PLAY_SIZE = 96;
constexpr uint32_t DARK = 0x0b1020, SURFACE = 0x1c2640, LIGHT = 0xffffff, DIMMED = 0x9aa6bd;

int levelOf(const int16_t *block, size_t frames)
{
    uint64_t energy = 0;
    for (size_t i = 0; i < frames; ++i) {
        const int32_t sample = block[i * BSP_AUDIO_VOICE_CHANNELS];
        energy += static_cast<int64_t>(sample) * sample;
    }
    if (!energy) return 0;
    const double db = 10 * std::log10(static_cast<double>(energy) / (frames * 32768.0 * 32768.0));
    return std::clamp(static_cast<int>((db - QUIET_DB) * 100 / (LOUD_DB - QUIET_DB)), 0, 100);
}

esp_err_t releaseAudio()
{
    const esp_err_t ret = bsp_audio_voice_close();
    return ret == ESP_OK ? bsp_extra_audio_session_release(BSP_EXTRA_AUDIO_OWNER_RECORDER) : ret;
}

void show(lv_obj_t *obj, bool visible)
{
    if (visible) lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

lv_obj_t *centeredLabel(lv_obj_t *parent, int y, int width, const lv_font_t *font, uint32_t color)
{
    auto *obj = app_ui::label(parent, "", CENTER_X - width / 2, y, width, font, color);
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
    return obj;
}
}

namespace esp_brookesia::apps {
Assistant *Assistant::instance_;
Assistant *Assistant::requestInstance()
{
    if (!instance_) instance_ = new (std::nothrow) Assistant;
    return instance_;
}
Assistant::Assistant() : App(tr(TXT_APP_ASSISTANT), nullptr, true, false, false) {}
Assistant::~Assistant() { close(); instance_ = nullptr; }

void Assistant::open()
{
    if (getId() < APP_ID_MIN) return;
    auto *phone = getSystem();
    auto &manager = phone->getManager();
    const auto send = [phone](int id, Context::AppEventType type) {
        const Context::AppEventData data = {.id = id, .type = type, .data = nullptr};
        phone->sendAppEvent(&data);
    };
    const auto *recents = phone->getDisplay().getRecentsScreen();
    const bool in_recents = recents && recents->checkVisible();
    // An app that was left for the desktop may still count as the active one.
    auto *front = in_recents || lv_screen_active() == phone->getDisplay().getMainScreen()
                  ? nullptr : manager.getActiveApp();
    if (front == this) return;
    const int previous = front ? front->getId() : 0;
    if (in_recents) phone->sendNavigateEvent(NavigateType::BACK); // hides the recent apps
    else if (front) phone->sendNavigateEvent(NavigateType::HOME); // pauses the app
    // A paused dictation screen starts afresh.
    if (manager.getRunningAppById(getId())) send(getId(), Context::AppEventType::STOP);
    // The framework keeps only two apps and closes any one of them to make room, so the choice
    // is made here: the app to return to stays. Closing an app of a group starts its menu,
    // which closes next.
    for (int i = 0; i < 8 && previous && manager.getRunningAppCount() > 1; ++i) {
        auto *other = manager.getRunningAppByIdenx(0);
        if (other->getId() == previous) other = manager.getRunningAppByIdenx(1);
        send(other->getId(), Context::AppEventType::STOP);
    }
    send(getId(), Context::AppEventType::START);
    previous_ = previous;
}

bool Assistant::back()
{
    const int previous = previous_;
    previous_ = 0;
    if (!notifyCoreClosed()) return false;
    auto *phone = getSystem();
    if (previous && phone->getManager().getRunningAppById(previous)) {
        const Context::AppEventData data = {.id = previous, .type = Context::AppEventType::START, .data = nullptr};
        phone->sendAppEvent(&data);
    }
    return true;
}

bool Assistant::run()
{
    close();
    createScreen();
    timer_ = lv_timer_create(poll, REFRESH_MS, this);
    if (!timer_) { close(); return false; }
    startRecording();
    return true;
}

void Assistant::createScreen()
{
    root_ = app_ui::box(lv_screen_active(), 0, 0, BSP_LCD_H_RES, BSP_LCD_V_RES, DARK, 0);
    lv_obj_add_flag(root_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(root_, tapEvent, LV_EVENT_CLICKED, this);
    auto *back_button = app_ui::button(root_, LV_SYMBOL_LEFT, 76, 40, 36, 36, 0, backEvent, this);
    lv_obj_set_style_bg_color(back_button, lv_color_hex(SURFACE), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(back_button, 0), lv_color_hex(LIGHT), 0);
    title_ = centeredLabel(root_, 46, 128, &ui_font_20, LIGHT);
    lv_label_set_long_mode(title_, LV_LABEL_LONG_DOT);
    lv_obj_set_height(title_, lv_font_get_line_height(&ui_font_20));
    circle_ = app_ui::box(root_, CENTER_X, CIRCLE_Y, 0, 0, app_ui::BLUE, LV_RADIUS_CIRCLE);
    lv_obj_add_flag(circle_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(circle_, circleEvent, LV_EVENT_CLICKED, this);
    symbol_ = app_ui::label(circle_, "", 0, 0, LV_SIZE_CONTENT, &ui_font_24, LIGHT);
    lv_obj_center(symbol_);
    time_ = centeredLabel(root_, 228, 220, &ui_font_18, DIMMED);
    hint_ = centeredLabel(root_, 256, 240, &ui_font_14, LIGHT);
    again_ = app_ui::button(root_, tr(TXT_AI_AGAIN), 100, 296, 160, 36, 0, againEvent, this, true);
}

void Assistant::startRecording()
{
    stop();
    count_ = 0;
    level_ = 0;
    finish_ = false;
    ai_connected_ = false;
    state_ = State::Starting;
    if (!recording_)
        recording_ = static_cast<int16_t *>(heap_caps_malloc(RECORDING_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (recording_) startWorker();
    else fail(TXT_MIC_ERR_MEMORY, ESP_ERR_NO_MEM);
    refresh();
}

void Assistant::startPlayback()
{
    stop(); // the recording worker may still be on its way out
    state_ = State::Playing;
    startWorker();
    refresh();
}

void Assistant::startWorker()
{
    if (!start("assistant", 6144, 4)) fail(TXT_MIC_ERR_TASK, ESP_ERR_NO_MEM);
}

bool Assistant::listening() const
{
    const State state = state_;
    return state == State::Starting || state == State::Listening;
}

void Assistant::finish()
{
    if (state_ == State::Listening) finish_ = true;
}

void Assistant::stopPlayback()
{
    if (state_ == State::Playing) stop();
}

void Assistant::fail(ui_text_id_t message, esp_err_t code)
{
    ESP_LOGE(TAG, "%s: %s", ui_text_in(UI_LANG_EN, message), esp_err_to_name(code));
    error_ = message;
    state_ = State::Failed;
}

esp_err_t Assistant::acquireAudio()
{
    // A failed codec close leaves the session held; closing it again recovers.
    if (bsp_extra_audio_session_get_owner() == BSP_EXTRA_AUDIO_OWNER_RECORDER && bsp_audio_voice_close() == ESP_OK)
        bsp_extra_audio_session_release(BSP_EXTRA_AUDIO_OWNER_RECORDER);
    for (unsigned attempt = 0; attempt < 40 && !stopping(); ++attempt) {
        if (bsp_extra_audio_session_acquire(BSP_EXTRA_AUDIO_OWNER_RECORDER) == ESP_OK) return ESP_OK;
        vTaskDelay(pdMS_TO_TICKS(25));
    }
    return ESP_ERR_INVALID_STATE;
}

void Assistant::work()
{
    const bool playing = state_ == State::Playing;
    auto *block = static_cast<int16_t *>(heap_caps_malloc(BLOCK_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!block) { fail(TXT_MIC_ERR_MEMORY, ESP_ERR_NO_MEM); return; }
    esp_err_t result = acquireAudio();
    if (result == ESP_OK) {
        result = playing ? play(block) : record(block);
        const esp_err_t released = releaseAudio();
        if (result == ESP_OK) result = released;
    }
    std::memset(block, 0, BLOCK_BYTES);
    heap_caps_free(block);
    if (result != ESP_OK && !stopping()) fail(TXT_SET_NO_AUDIO, result);
    else if (playing) state_ = State::Done;
    else if (!stopping()) deliver();
}

// The first microphone only; the codec delivers two.
esp_err_t Assistant::record(int16_t *block)
{
    esp_err_t ret = bsp_audio_voice_open(RATE, true);
    uint32_t warmup = RATE / 5;
    unsigned silent = 0;
    while (ret == ESP_OK && !stopping() && !finish_ && count_ < MAX_SAMPLES) {
        size_t received = 0;
        ret = bsp_audio_voice_read(block, BLOCK_BYTES, &received, IO_TIMEOUT_MS);
        if (ret == ESP_ERR_TIMEOUT) ret = ESP_OK;
        if (received % FRAME_BYTES) ret = ESP_FAIL;
        if (ret != ESP_OK) break;
        const size_t frames = received / FRAME_BYTES;
        if (!frames) {
            if (++silent >= 30) ret = ESP_ERR_TIMEOUT;
            continue;
        }
        silent = 0;
        if (warmup) {
            warmup -= std::min<uint32_t>(warmup, frames);
            continue;
        }
        state_ = State::Listening;
        level_ = std::max(levelOf(block, frames), level_ - LEVEL_FALL);
        const uint32_t count = count_;
        const size_t kept = std::min<size_t>(frames, MAX_SAMPLES - count);
        for (size_t i = 0; i < kept; ++i) recording_[count + i] = block[i * BSP_AUDIO_VOICE_CHANNELS];
        count_ = count + kept;
    }
    return ret;
}

esp_err_t Assistant::play(int16_t *block)
{
    esp_err_t ret = bsp_audio_voice_open(RATE, false);
    if (ret == ESP_OK) ret = bsp_audio_voice_mute(false);
    const uint32_t count = count_;
    for (uint32_t position = 0; ret == ESP_OK && position < count && !stopping(); position += BLOCK_FRAMES) {
        const size_t frames = std::min<size_t>(BLOCK_FRAMES, count - position);
        for (size_t i = 0; i < frames; ++i) block[i * 2] = block[i * 2 + 1] = recording_[position + i];
        const size_t bytes = frames * FRAME_BYTES;
        size_t offset = 0;
        unsigned stalled = 0;
        while (ret == ESP_OK && offset < bytes && !stopping()) {
            size_t written = 0;
            ret = bsp_audio_voice_write(reinterpret_cast<uint8_t *>(block) + offset, bytes - offset, &written,
                                        IO_TIMEOUT_MS);
            if (ret == ESP_ERR_TIMEOUT) ret = ESP_OK;
            if (written % FRAME_BYTES || written > bytes - offset || (!written && ++stalled >= 5)) ret = ESP_FAIL;
            if (written) stalled = 0;
            offset += written;
        }
    }
    // Let the DMA buffers play out.
    if (ret == ESP_OK && !stopping()) vTaskDelay(pdMS_TO_TICKS(110));
    return ret;
}

// The audio is released before the recording is handed over.
void Assistant::deliver()
{
    ai_connected_ = local_ai_process(recording_, count_, RATE) == ESP_OK;
    state_ = State::Done;
}

void Assistant::refresh()
{
    const State state = state_;
    // While listening a short press of BOOT ends the dictation; afterwards it is standby again.
    if (listening()) BootPress::claim(bootPressed, this);
    else BootPress::release(this);

    const bool done = state == State::Done || state == State::Playing;
    const uint32_t count = count_;
    const unsigned long seconds = count / RATE, tenths = count % RATE * 10 / RATE;
    char time[40] = "";
    if (done) std::snprintf(time, sizeof(time), tr(TXT_AI_LENGTH), seconds, tenths);
    else if (listening())
        std::snprintf(time, sizeof(time), tr(TXT_MIC_TIME), seconds, tenths,
                      static_cast<unsigned long>(SECONDS), 0ul);

    ui_text_id_t title = TXT_APP_ASSISTANT, hint = TXT_MIC_STARTING;
    if (state == State::Listening) { title = TXT_AI_LISTENING; hint = TXT_AI_HINT; }
    else if (done) { title = TXT_AI_DONE; hint = TXT_AI_NOT_CONNECTED; }
    else if (state == State::Failed) hint = error_;
    app_ui::text(title_, tr(title));
    app_ui::text(hint_, done && ai_connected_ ? "" : tr(hint));
    app_ui::text(time_, time);
    app_ui::text(symbol_, !done ? "" : state == State::Playing ? LV_SYMBOL_STOP : LV_SYMBOL_PLAY);

    const int size = done ? PLAY_SIZE : CIRCLE_MIN + level_ * (CIRCLE_MAX - CIRCLE_MIN) / 100;
    if (lv_obj_get_style_width(circle_, LV_PART_MAIN) != size) {
        lv_obj_set_size(circle_, size, size);
        lv_obj_set_pos(circle_, CENTER_X - size / 2, CIRCLE_Y - size / 2);
    }
    show(circle_, state != State::Failed && !(done && !count));
    show(again_, done || state == State::Failed);
}

void Assistant::poll(lv_timer_t *timer) { static_cast<Assistant *>(lv_timer_get_user_data(timer))->refresh(); }

void Assistant::backEvent(lv_event_t *event) { static_cast<Assistant *>(lv_event_get_user_data(event))->back(); }

void Assistant::tapEvent(lv_event_t *event) { static_cast<Assistant *>(lv_event_get_user_data(event))->finish(); }

void Assistant::circleEvent(lv_event_t *event)
{
    auto *app = static_cast<Assistant *>(lv_event_get_user_data(event));
    const State state = app->state_;
    if (state == State::Done) app->startPlayback();
    else if (state == State::Playing) app->stopPlayback();
    else app->finish();
}

void Assistant::againEvent(lv_event_t *event) { static_cast<Assistant *>(lv_event_get_user_data(event))->startRecording(); }

void Assistant::bootPressed(void *context) { static_cast<Assistant *>(context)->finish(); }

// Joins the worker, which releases the audio, then wipes and frees the recording.
void Assistant::discard()
{
    stop();
    state_ = State::Idle;
    count_ = 0;
    if (!recording_) return;
    std::memset(recording_, 0, RECORDING_BYTES);
    heap_caps_free(recording_);
    recording_ = nullptr;
}

bool Assistant::pause()
{
    if (timer_) lv_timer_pause(timer_);
    BootPress::release(this);
    previous_ = 0;
    discard();
    return true;
}

bool Assistant::resume()
{
    if (timer_) lv_timer_resume(timer_);
    startRecording();
    return true;
}

bool Assistant::close()
{
    if (timer_) { lv_timer_delete(timer_); timer_ = nullptr; }
    BootPress::release(this);
    discard();
    if (root_) { lv_obj_delete(root_); root_ = nullptr; }
    return true;
}
}
