/*
 * MIDI over the USB cable. The nRF54's own USB pins aren't connected on this board, so MIDI goes over the
 * console's serial line to the SAMD11, whose firmware (usb-bridge/) presents it as a USB MIDI device.
 */
#ifndef USB_MIDI_H
#define USB_MIDI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "midi_rx.h"

/* MIDI from the computer goes to the handlers, on the system work queue. */
void usb_midi_init(const struct midi_rx_handlers *handlers);

/* A computer is using the USB MIDI device now. */
bool usb_midi_connected(void);

/* Return 0, -ENOTCONN without a computer, or -EBUSY when earlier messages are still going out. */
int usb_midi_send_cc(uint8_t channel, uint8_t cc, uint8_t value);
/* A SysEx message, given without its F0 and F7. Busy while anything is queued. */
int usb_midi_send_sysex(const uint8_t *data, size_t len);

#endif
