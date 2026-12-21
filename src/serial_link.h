/*
 * How MIDI travels between the nRF54 and the SAMD11 USB chip, over the serial line that also carries the
 * console. Used by both firmwares.
 *
 * Console text is ASCII, so bytes with the top bit set are free for the link. Each MIDI byte goes as two of
 * them, so text and MIDI may mix at any point and are told apart one byte at a time:
 *
 *   00-7f  console text
 *   80-8f  high half of a MIDI byte
 *   90-9f  low half of a MIDI byte
 *   a0     USB chip to nRF54: no computer (charger, or the computer sleeps)
 *   a1     USB chip to nRF54: a computer is using the USB MIDI device; repeated every LINK_BEAT_MS
 *
 * The USB chip is only powered from USB, so pulling the cable stops the beats. Seeed's original firmware for
 * it never sends any, and the pedal then behaves as if it had no USB MIDI.
 */
#ifndef SERIAL_LINK_H
#define SERIAL_LINK_H

#include <stdbool.h>
#include <stdint.h>

#define LINK_BAUD 115200
#define LINK_BEAT_MS 100
#define LINK_TIMEOUT_MS 350

#define LINK_HIGH 0x80
#define LINK_LOW 0x90
#define LINK_DOWN 0xa0
#define LINK_UP 0xa1

static inline bool link_is_text(uint8_t b)
{
	return b < 0x80;
}

static inline void link_encode(uint8_t midi, uint8_t out[2])
{
	out[0] = LINK_HIGH | midi >> 4;
	out[1] = LINK_LOW | (midi & 0x0f);
}

struct link_decoder {
	uint8_t high; /* waiting high half including its tag, 0 when none */
};

/* Takes one received link byte. Returns the MIDI byte it completes, or -1. */
static inline int link_decode(struct link_decoder *d, uint8_t b)
{
	uint8_t high = d->high;

	d->high = 0;
	if ((b & 0xf0) == LINK_HIGH) {
		d->high = b;
	} else if ((b & 0xf0) == LINK_LOW && high) {
		return (high & 0x0f) << 4 | (b & 0x0f);
	}
	return -1;
}

#endif
