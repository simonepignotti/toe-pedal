/*
 * Parser for MIDI from the host, as plain bytes or as BLE-MIDI packets. Plain C with no Zephyr dependencies, so the host tests can
 * build it.
 */
#ifndef MIDI_RX_H
#define MIDI_RX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MIDI_RX_SYSEX_MAX 32 /* longer SysEx messages are dropped */

struct midi_rx_handlers {
	/* A complete channel message. d2 is 0 for the messages that have one data byte. */
	void (*channel)(uint8_t status, uint8_t d1, uint8_t d2);
	/* A complete SysEx message, without the F0 and F7. */
	void (*sysex)(const uint8_t *data, size_t len);
};

struct midi_rx {
	uint8_t status; /* running status, 0 when none */
	uint8_t data[2];
	uint8_t have;
	bool in_sysex;
	bool overflow;
	size_t sysex_len;
	uint8_t sysex[MIDI_RX_SYSEX_MAX];
};

/* Forgets any partial message, for a new connection. */
void midi_rx_reset(struct midi_rx *rx);

/* Parses one byte of a plain MIDI stream. */
void midi_rx_byte(struct midi_rx *rx, const struct midi_rx_handlers *h, uint8_t b);

/* Parses one BLE-MIDI packet (one characteristic write). */
void midi_rx_packet(struct midi_rx *rx, const struct midi_rx_handlers *h, const uint8_t *buf, size_t len);

#endif
