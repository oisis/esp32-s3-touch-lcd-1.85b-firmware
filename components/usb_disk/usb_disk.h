/* The SD card as a USB disk.
 *
 * Disk mode is a separate start of the board: it shows one screen, runs no APP and no Wi-Fi,
 * and never mounts the card itself. Leaving it is a normal restart, which also gives the USB
 * port back to the serial console. */
#pragma once
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Restarts the board into disk mode. Does not return. */
void usb_disk_enter(void);

/* Whether this start was requested by usb_disk_enter(). Clears the request, so a crash or a
 * later restart leads to the normal desktop. Call once at boot. */
bool usb_disk_requested(void);

/* Shows the disk screen and offers the card to the computer. Call after bsp_init() and
 * settings_service_start(), without the display lock, instead of starting the desktop.
 * An error is shown on the screen, which always offers the way back. */
void usb_disk_run(void);

/* Watches for a computer and offers disk mode in a small window over the desktop.
 * Call once, with the display lock held. */
bool usb_disk_prompt_start(void);

/* Whether that window is open. With the display lock held. */
bool usb_disk_prompt_shown(void);

#ifdef __cplusplus
}
#endif
