#include "midi_events.h"

#include <string.h>

#define CIN_SYSEX 0x4 /* starts or continues, 3 bytes */
#define CIN_SYSEX_END_1 0x5
#define CIN_SYSEX_END_3 0x7
#define CIN_CC 0xb
/* Pedal SysEx messages are at most 17 bytes long. */
#define SYSEX_EVENTS 6

static void fill(uint8_t event[4], uint8_t cin, const uint8_t *bytes, int n)
{
	memset(event, 0, 4);
	event[0] = cin;
	memcpy(&event[1], bytes, n);
}

bool midi_pack(struct midi_packer *p, uint8_t b, uint8_t event[4])
{
	if (b >= 0xf8) {
		return false; /* the pedal sends no real-time messages */
	}
	if (b == 0xf7) {
		if (!p->sysex) {
			return false;
		}
		p->data[p->have++] = b;
		fill(event, CIN_SYSEX_END_1 + p->have - 1, p->data, p->have);
		p->sysex = false;
		p->have = 0;
		return true;
	}
	if (b & 0x80) {
		p->sysex = b == 0xf0;
		p->status = b < 0xf0 ? b : 0;
		p->have = 0;
		if (p->sysex) {
			p->data[p->have++] = b;
		}
		return false;
	}

	if (p->sysex) {
		p->data[p->have++] = b;
		if (p->have < 3) {
			return false;
		}
		fill(event, CIN_SYSEX, p->data, 3);
		p->have = 0;
		return true;
	}
	if (p->status == 0) {
		return false;
	}
	p->data[0] = p->status;
	p->data[++p->have] = b;

	uint8_t kind = p->status >> 4;

	if (p->have < (kind == 0xc || kind == 0xd ? 1 : 2)) {
		return false;
	}
	fill(event, kind, p->data, p->have + 1);
	p->have = 0;
	return true;
}

int midi_event_length(const uint8_t event[4])
{
	static const uint8_t lengths[16] = {0, 0, 2, 3, 3, 1, 2, 3, 3, 3, 3, 3, 2, 2, 3, 1};

	return event[1] >= 0xf8 ? 0 : lengths[event[0] & 0x0f];
}

static void append(struct midi_queue *q, const uint8_t event[4])
{
	memcpy(q->events[q->count++], event, 4);
}

void midi_queue_push(struct midi_queue *q, const uint8_t event[4])
{
	const int room = (int)(sizeof(q->events) / 4) - q->count;
	uint8_t cin = event[0] & 0x0f;

	if (cin == CIN_CC) {
		bool same = q->has_cc && q->cc[1] == event[1] && q->cc[2] == event[2];

		if (q->has_cc && !same && !q->in_sysex && room > 0) {
			append(q, q->cc); /* another controller's: keep both */
		}
		memcpy(q->cc, event, 4);
		q->has_cc = true;
		return;
	}

	bool sysex_end = cin >= CIN_SYSEX_END_1 && cin <= CIN_SYSEX_END_3;

	if (event[1] == 0xf0) {
		q->skipping = room < SYSEX_EVENTS;
	}
	if (q->skipping || room == 0) {
		if (sysex_end) {
			q->skipping = false;
		}
		return;
	}
	append(q, event);
	if (cin == CIN_SYSEX) {
		q->in_sysex = true;
	} else if (sysex_end) {
		q->in_sysex = false;
	}
}

int midi_queue_take(struct midi_queue *q, uint8_t *packet)
{
	int size = q->count * 4;

	memcpy(packet, q->events, size);
	q->count = 0;
	if (q->has_cc && !q->in_sysex) { /* a controller message can't go inside a SysEx */
		memcpy(packet + size, q->cc, 4);
		size += 4;
		q->has_cc = false;
	}
	return size;
}
