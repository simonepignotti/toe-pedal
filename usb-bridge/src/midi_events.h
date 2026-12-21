/*
 * Converts between a MIDI byte stream and USB MIDI's 4-byte events (USB MIDI 1.0 chapter 4), and queues
 * events for the computer. No hardware access, so the host tests can build it.
 */
#ifndef MIDI_EVENTS_H
#define MIDI_EVENTS_H

#include <stdbool.h>
#include <stdint.h>

#define MIDI_USB_PACKET 64

struct midi_packer {
	uint8_t status; /* running status, 0 when none */
	uint8_t have;
	uint8_t data[3];
	bool sysex;
};

/* Takes one MIDI byte. Returns true and fills event when it completes one. */
bool midi_pack(struct midi_packer *p, uint8_t b, uint8_t event[4]);

/* The number of MIDI bytes in event[1..3]. 0 for events the pedal has no use for, such as MIDI clock. */
int midi_event_length(const uint8_t event[4]);

/*
 * Events waiting for the computer to fetch them. Of a controller's values only the newest is kept, so a
 * computer that stops reading for a while then gets the current value and not a queue of old ones.
 */
struct midi_queue {
	uint8_t events[MIDI_USB_PACKET / 4 - 1][4];
	uint8_t count;
	uint8_t cc[4];
	bool has_cc;
	bool in_sysex; /* the last queued event leaves a SysEx open */
	bool skipping; /* dropping a SysEx that there was no room for */
};

void midi_queue_push(struct midi_queue *q, const uint8_t event[4]);
/* Moves what can go now into packet, which holds MIDI_USB_PACKET bytes. Returns its length. */
int midi_queue_take(struct midi_queue *q, uint8_t *packet);

#endif
