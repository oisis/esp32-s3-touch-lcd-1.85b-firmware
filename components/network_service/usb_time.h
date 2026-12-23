#pragma once
#include <stdbool.h>

/* Starts the task that reads time lines from the USB Serial/JTAG port.
 * Call once, after the network worker exists. */
bool usb_time_start(void);
