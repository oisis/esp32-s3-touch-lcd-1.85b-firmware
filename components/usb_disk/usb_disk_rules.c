#include "usb_disk_rules.h"

void usb_disk_leave_init(usb_disk_leave_t *leave, uint32_t now_ms)
{
    *leave = (usb_disk_leave_t){.start_ms = now_ms};
}

/* Runs a timer for as long as the condition holds and tells whether it has expired. */
static bool held_for(bool condition, bool *running, uint32_t *since_ms, uint32_t now_ms, uint32_t limit_ms)
{
    if (!condition) {
        *running = false;
        return false;
    }
    if (!*running) {
        *running = true;
        *since_ms = now_ms;
    }
    return now_ms - *since_ms >= limit_ms;
}

static bool card_in_use(usb_disk_link_t link)
{
    return link.attached && !link.suspended && !link.ejected;
}

usb_disk_status_t usb_disk_leave_update(usb_disk_leave_t *leave, usb_disk_link_t link, uint32_t now_ms)
{
    leave->link = link;
    if (link.attached) leave->had_computer = true;
    const bool let_go = leave->had_computer && (link.ejected || !link.attached);
    const bool asleep = leave->had_computer && link.attached && link.suspended;
    const bool gone_expired = held_for(let_go, &leave->gone, &leave->gone_ms, now_ms, USB_DISK_EJECT_LEAVE_MS);
    const bool sleep_expired =
        held_for(asleep, &leave->asleep, &leave->asleep_ms, now_ms, USB_DISK_SUSPEND_LEAVE_MS);
    const bool nobody_came = !leave->had_computer && now_ms - leave->start_ms >= USB_DISK_NO_COMPUTER_LEAVE_MS;
    if (gone_expired || sleep_expired || nobody_came) return USB_DISK_LEAVE;
    return card_in_use(link) ? USB_DISK_ACTIVE : USB_DISK_WAITING;
}

bool usb_disk_leave_asking(const usb_disk_leave_t *leave, uint32_t now_ms)
{
    return leave->asked && card_in_use(leave->link) && now_ms - leave->asked_ms < USB_DISK_CONFIRM_MS;
}

bool usb_disk_leave_button(usb_disk_leave_t *leave, uint32_t now_ms)
{
    if (!card_in_use(leave->link) || usb_disk_leave_asking(leave, now_ms)) return true;
    leave->asked = true;
    leave->asked_ms = now_ms;
    return false;
}

void usb_disk_prompt_init(usb_disk_prompt_t *prompt, bool cable_powered_on, uint32_t now_ms)
{
    *prompt = (usb_disk_prompt_t){.starting = !cable_powered_on, .start_ms = now_ms};
}

/* Follows the connection; a short dropout stays the same connection. */
static void prompt_follow(usb_disk_prompt_t *prompt, bool connected, uint32_t now_ms)
{
    if (prompt->session && prompt->lost && now_ms - prompt->lost_ms >= USB_DISK_RECONNECT_MS) {
        prompt->session = false;
    }
    if (!connected) {
        if (prompt->session && !prompt->lost) {
            prompt->lost = true;
            prompt->lost_ms = now_ms;
        }
        return;
    }
    if (!prompt->session) {
        prompt->session = true;
        prompt->since_ms = now_ms;
        prompt->quiet = prompt->starting;
    }
    prompt->lost = false;
}

bool usb_disk_prompt_update(usb_disk_prompt_t *prompt, bool connected, bool card_ready, uint32_t now_ms)
{
    if (now_ms - prompt->start_ms >= USB_DISK_START_QUIET_MS) prompt->starting = false;
    prompt_follow(prompt, connected, now_ms);
    return connected && card_ready && !prompt->quiet && now_ms - prompt->since_ms >= USB_DISK_PROMPT_DELAY_MS;
}

void usb_disk_prompt_dismiss(usb_disk_prompt_t *prompt)
{
    prompt->quiet = true;
}
