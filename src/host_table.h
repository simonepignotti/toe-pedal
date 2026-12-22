/*
 * The Bluetooth hosts the pedal knows: paired ones and those connected now, each in a slot that stays the
 * same while the host is known, so the settings page can point at one. Plain C with no Zephyr dependencies.
 */
#ifndef HOST_TABLE_H
#define HOST_TABLE_H

#include <stdbool.h>
#include <stdint.h>

#define HOST_SLOTS 10    /* 8 paired and 2 connected without pairing */
#define HOST_NAME_MAX 28 /* with the final 0; longer names are cut */

struct host {
	uint8_t addr[7]; /* address type, then the address */
	bool used;
	bool paired;
	bool connected;
	uint8_t link; /* which connection, while connected */
	char name[HOST_NAME_MAX]; /* UTF-8, empty until the host has told it */
};

struct host_table {
	struct host slots[HOST_SLOTS];
};

/*
 * Brings the table up to date with the hosts that are paired or connected now. A host keeps its slot, and
 * its name when the new entry has none. A connection whose address changes, as when pairing reveals the
 * host's real one, is still the same host. Returns the slots that changed, as bits.
 */
uint32_t host_table_update(struct host_table *t, const struct host *now, int count);

/* A 14-bit check value from the address, so a request about a slot can't hit another host that got it since. */
uint16_t host_tag(const struct host *h);

#endif
