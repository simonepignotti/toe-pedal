/* MIDI over Bluetooth LE peripheral (the standard BLE-MIDI service). */
#ifndef BLE_MIDI_H
#define BLE_MIDI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "midi_rx.h"

struct ble_midi_status {
	bool connected;
	bool subscribed; /* the host enabled notifications: messages can go out */
	bool encrypted;
	uint32_t interval_us;
	uint32_t sent;
	uint32_t busy; /* sends refused because earlier ones were still queued */
};

/*
 * Enables Bluetooth, loads settings (bonds and the app's own) and starts advertising. MIDI from the host
 * goes to the handlers, in the Bluetooth thread.
 */
int ble_midi_init(const struct midi_rx_handlers *handlers);

/* Returns 0, -ENOTCONN when nobody is listening, or -EBUSY when the link is still sending earlier ones. */
int ble_midi_send_cc(uint8_t channel, uint8_t cc, uint8_t value);

#define BLE_MIDI_SYSEX_MAX 15 /* what fits in one packet on any link */

/*
 * Sends a SysEx message, given without its F0 and F7. Returns the same as ble_midi_send_cc, but is busy
 * while anything is queued, which leaves room for controller values.
 */
int ble_midi_send_sysex(const uint8_t *data, size_t len);

/* A host is connected and wants MIDI. */
bool ble_midi_listening(void);

void ble_midi_get_status(struct ble_midi_status *out);

/* Removes all bonds, disconnects and advertises again. */
void ble_midi_forget_hosts(void);

#endif
