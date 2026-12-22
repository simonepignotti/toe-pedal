/*
 * Who the pedal is paired with and connected to over Bluetooth, by name, disconnecting or forgetting them, and
 * who can find it.
 *
 * With nothing connected, any device can find and connect to the pedal. With one connected, only the other
 * paired ones can: the radio ignores everyone else, and what it sends carries no name. ble_hosts_open lets
 * new devices in for a while. With two connected nobody else can.
 */
#ifndef BLE_HOSTS_H
#define BLE_HOSTS_H

#include <stdbool.h>
#include <stdint.h>

#include "host_table.h"

/* Before Bluetooth starts. */
void ble_hosts_init(void);
/* Starts advertising, once the stored settings are loaded. */
void ble_hosts_start(void);

/* False when the slot is empty. */
bool ble_hosts_get(int slot, struct host *out);
enum ble_visibility {
	BLE_CLOSED,      /* nobody can connect */
	BLE_PAIRED_ONLY, /* only paired devices */
	BLE_OPEN,        /* any device */
};

enum ble_visibility ble_hosts_visibility(void);

#define BLE_HOSTS_VISIBILITY_CHANGED (1u << 31)
/* The slots that changed since the last call, as bits, and the bit above. For the main loop. */
uint32_t ble_hosts_take_changed(void);

/*
 * These return at once and act in the background. For one host, the tag must be host_tag() of the one meant.
 * Forgetting also disconnects. The host keeps its own half of the pairing, which its user has to remove.
 */
void ble_hosts_disconnect(int slot, uint16_t tag);
void ble_hosts_forget(int slot, uint16_t tag);
void ble_hosts_disconnect_all(void);
void ble_hosts_forget_all(void);
/* Lets new devices find the pedal for two minutes, or until two are connected. */
void ble_hosts_open(void);

#endif
