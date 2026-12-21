/*
 * A BLE-MIDI packet is a header byte followed by MIDI bytes, with a timestamp byte in front of each
 * status byte. Header, timestamps and status bytes all have the top bit set, so they are told apart by
 * position: after the header, a top-bit byte is a timestamp unless the byte before it was one.
 *
 * A SysEx message may continue over several packets, and real-time messages may appear inside it.
 */
#include "midi_rx.h"

#include <string.h>

#define SYSEX_START 0xf0
#define SYSEX_END 0xf7
#define REALTIME_FIRST 0xf8

void midi_rx_reset(struct midi_rx *rx)
{
	memset(rx, 0, sizeof(*rx));
}

static void end_sysex(struct midi_rx *rx, const struct midi_rx_handlers *h)
{
	if (rx->in_sysex && !rx->overflow) {
		h->sysex(rx->sysex, rx->sysex_len);
	}
	rx->in_sysex = false;
}

static void on_status(struct midi_rx *rx, const struct midi_rx_handlers *h, uint8_t b)
{
	if (b >= REALTIME_FIRST) {
		return; /* clock and the like: may sit in the middle of anything, and none are used */
	}
	if (b == SYSEX_END) {
		end_sysex(rx, h);
	} else {
		rx->in_sysex = b == SYSEX_START; /* any other status cuts off an unfinished SysEx */
		rx->overflow = false;
		rx->sysex_len = 0;
	}
	/* System messages cancel running status, and their data bytes are then ignored. */
	rx->status = b < SYSEX_START ? b : 0;
	rx->have = 0;
}

static void on_data(struct midi_rx *rx, const struct midi_rx_handlers *h, uint8_t b)
{
	if (rx->in_sysex) {
		if (rx->sysex_len < sizeof(rx->sysex)) {
			rx->sysex[rx->sysex_len++] = b;
		} else {
			rx->overflow = true;
		}
		return;
	}
	if (rx->status == 0) {
		return;
	}
	rx->data[rx->have++] = b;

	uint8_t kind = rx->status & 0xf0;
	bool one_byte = kind == 0xc0 || kind == 0xd0;

	if (one_byte || rx->have == 2) {
		h->channel(rx->status, rx->data[0], one_byte ? 0 : rx->data[1]);
		rx->have = 0;
	}
}

void midi_rx_byte(struct midi_rx *rx, const struct midi_rx_handlers *h, uint8_t b)
{
	if (b & 0x80) {
		on_status(rx, h, b);
	} else {
		on_data(rx, h, b);
	}
}

void midi_rx_packet(struct midi_rx *rx, const struct midi_rx_handlers *h, const uint8_t *buf, size_t len)
{
	bool after_timestamp = false;

	if (len < 2 || !(buf[0] & 0x80)) {
		return;
	}

	/* Only SysEx carries over from the previous packet. */
	rx->status = 0;
	rx->have = 0;

	for (size_t i = 1; i < len; i++) {
		if (!(buf[i] & 0x80)) {
			after_timestamp = false;
			on_data(rx, h, buf[i]);
		} else if (after_timestamp) {
			after_timestamp = false;
			on_status(rx, h, buf[i]);
		} else {
			after_timestamp = true;
		}
	}

	/* A packet can't end on a timestamp, so this is an F7 from a sender that left its timestamp out. */
	if (after_timestamp && buf[len - 1] == SYSEX_END) {
		end_sysex(rx, h);
	}
}
