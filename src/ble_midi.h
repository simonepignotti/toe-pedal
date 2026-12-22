/* MIDI over Bluetooth LE peripheral (the standard BLE-MIDI service). */
#ifndef BLE_MIDI_H
#define BLE_MIDI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "midi_rx.h"

#define BLE_MIDI_LINKS 2 /* connections at once; must equal CONFIG_BT_MAX_CONN */
#define BLE_MIDI_SERVICE_UUID BT_UUID_128_ENCODE(0x03b80e5a, 0xede8, 0x4b33, 0xa751, 0x6ce34ec4c700)

struct ble_midi_status {
	bool connected;
	bool subscribed; /* the host enabled notifications: messages can go out */
	bool encrypted;
	uint32_t interval_us;
	uint32_t sent;
	uint32_t busy; /* sends refused because earlier ones were still queued */
};

/*
 * Enables Bluetooth, loads settings (pairings and the app's own) and starts advertising. MIDI from the host
 * on link i goes to handlers[i], in the Bluetooth thread.
 */
int ble_midi_init(const struct midi_rx_handlers *const handlers[BLE_MIDI_LINKS]);

/* Returns 0, -ENOTCONN when nobody is listening, or -EBUSY when the link is still sending earlier ones. */
int ble_midi_send_cc(int link, uint8_t channel, uint8_t cc, uint8_t value);

#define BLE_MIDI_SYSEX_MAX 15 /* what fits in one packet on any link */

/*
 * Sends a SysEx message, given without its F0 and F7. Returns the same as ble_midi_send_cc, but is busy
 * while anything is queued, which leaves room for controller values.
 */
int ble_midi_send_sysex(int link, const uint8_t *data, size_t len);

/* The links with a host that wants MIDI, as bits. */
unsigned int ble_midi_listening(void);

void ble_midi_get_status(int link, struct ble_midi_status *out);

#endif
