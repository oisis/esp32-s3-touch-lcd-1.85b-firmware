/* When disk mode ends by itself and when it is offered on the desktop. Plain C, so the host
 * tests can run it. Every time is in milliseconds. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define USB_DISK_EJECT_LEAVE_MS 2000
#define USB_DISK_SUSPEND_LEAVE_MS 10000
#define USB_DISK_NO_COMPUTER_LEAVE_MS 120000
#define USB_DISK_CONFIRM_MS 10000
#define USB_DISK_PROMPT_DELAY_MS 3000
#define USB_DISK_RECONNECT_MS 1000
/* After a restart a computer needs a few seconds to find the board again. */
#define USB_DISK_START_QUIET_MS 10000

/* What the computer does with the card. */
typedef struct {
    bool attached;  /* configured by a computer */
    bool suspended; /* bus asleep, which is also how a removed cable looks */
    bool ejected;   /* the computer let the card go */
} usb_disk_link_t;

typedef enum { USB_DISK_WAITING, USB_DISK_ACTIVE, USB_DISK_LEAVE } usb_disk_status_t;

typedef struct {
    usb_disk_link_t link;
    bool had_computer, gone, asleep, asked;
    uint32_t start_ms, gone_ms, asleep_ms, asked_ms;
} usb_disk_leave_t;

void usb_disk_leave_init(usb_disk_leave_t *leave, uint32_t now_ms);
usb_disk_status_t usb_disk_leave_update(usb_disk_leave_t *leave, usb_disk_link_t link, uint32_t now_ms);
/* A tap on Finish. True: leave now. False: the computer uses the card, so ask to eject first. */
bool usb_disk_leave_button(usb_disk_leave_t *leave, uint32_t now_ms);
/* Whether the question asked by the button still waits for the second tap. */
bool usb_disk_leave_asking(const usb_disk_leave_t *leave, uint32_t now_ms);

typedef struct {
    bool starting, session, lost, quiet;
    uint32_t start_ms, since_ms, lost_ms;
} usb_disk_prompt_t;

/* cable_powered_on: the cable switched the board on, so a connection found at start counts. After
 * any other start such a connection is an old one and stays quiet. */
void usb_disk_prompt_init(usb_disk_prompt_t *prompt, bool cable_powered_on, uint32_t now_ms);
/* Returns whether the offer is on the screen. */
bool usb_disk_prompt_update(usb_disk_prompt_t *prompt, bool connected, bool card_ready, uint32_t now_ms);
/* "Not now": quiet until the computer is disconnected and connected again. */
void usb_disk_prompt_dismiss(usb_disk_prompt_t *prompt);

#ifdef __cplusplus
}
#endif
