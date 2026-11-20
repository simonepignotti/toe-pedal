/* MIDI over Bluetooth LE peripheral (the standard BLE-MIDI service), send only. */
#ifndef BLE_MIDI_H
#define BLE_MIDI_H

#include <stdbool.h>
#include <stdint.h>

struct ble_midi_status {
	bool connected;
	bool subscribed; /* the host enabled notifications: messages can go out */
	bool encrypted;
	uint32_t interval_us;
	uint32_t sent;
	uint32_t busy; /* sends refused because earlier ones were still queued */
};

/* Enables Bluetooth, loads settings (bonds and the app's own) and starts advertising. */
int ble_midi_init(void);

/* Returns 0, -ENOTCONN when nobody is listening, or -EBUSY when the link is still sending earlier ones. */
int ble_midi_send_cc(uint8_t channel, uint8_t cc, uint8_t value);

void ble_midi_get_status(struct ble_midi_status *out);

/* Removes all bonds, disconnects and advertises again. */
void ble_midi_forget_hosts(void);

#endif
