/*
 * Host tests for USB MIDI: the serial link shared with the console, the USB chip's event conversion and
 * queue, both directions end to end, and the USB descriptors.
 */
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "midi_events.h"
#include "midi_rx.h"
#include "serial_link.h"
#include "usb_descriptors.h"

/* ---- Pedal to computer: MIDI bytes and console text mixed on the line ---- */

struct line {
	uint8_t bytes[4096];
	int n;
};

static void put_midi(struct line *l, const uint8_t *midi, int n, bool noisy)
{
	static const char text[] = "uart:~$ pedal status\r\n\x1b[1;32m";

	for (int i = 0; i < n; i++) {
		uint8_t link[2];

		link_encode(midi[i], link);
		for (int j = 0; j < 2; j++) {
			for (int k = noisy ? rand() % 4 : 0; k > 0; k--) {
				l->bytes[l->n++] = text[rand() % (sizeof(text) - 1)];
			}
			CHECK(!link_is_text(link[j]), "link bytes have the top bit");
			l->bytes[l->n++] = link[j];
		}
	}
}

struct bridge {
	struct link_decoder decoder;
	struct midi_packer packer;
	struct midi_queue queue;
	int text;
};

static void feed_bridge(struct bridge *b, const struct line *l)
{
	for (int i = 0; i < l->n; i++) {
		uint8_t event[4];
		int midi;

		if (link_is_text(l->bytes[i])) {
			b->text++;
			continue;
		}
		midi = link_decode(&b->decoder, l->bytes[i]);
		if (midi >= 0 && midi_pack(&b->packer, midi, event)) {
			midi_queue_push(&b->queue, event);
		}
	}
}

/* Takes a USB packet and returns the MIDI bytes in it. */
static int take(struct bridge *b, uint8_t *midi)
{
	uint8_t packet[MIDI_USB_PACKET];
	int size = midi_queue_take(&b->queue, packet), n = 0;

	CHECK(size <= MIDI_USB_PACKET && size % 4 == 0, "packet size %d", size);
	for (int i = 0; i < size; i += 4) {
		int len = midi_event_length(&packet[i]);

		memcpy(&midi[n], &packet[i + 1], len);
		n += len;
	}
	return n;
}

static void test_link(void)
{
	struct link_decoder d = {0};

	for (int b = 0; b < 256; b++) {
		uint8_t link[2];

		link_encode(b, link);
		CHECK(link_decode(&d, link[0]) == -1 && link_decode(&d, link[1]) == b, "byte %02x", b);
	}
	/* A lost half costs one byte, not the ones after it. */
	link_decode(&d, 0x89);
	CHECK(link_decode(&d, 0x8b) == -1 && link_decode(&d, 0x90) == 0xb0, "lost low half");
	CHECK(link_decode(&d, 0x91) == -1, "lost high half");
	CHECK(link_decode(&d, LINK_UP) == -1 && link_decode(&d, 0xff) == -1, "control and unknown bytes");
}

static void test_to_computer(void)
{
	static const uint8_t cc[] = {0xb0, 11, 64};
	uint8_t sysex[17] = {0xf0, 0x7d, 'T', 'P', 0x42};
	uint8_t midi[256];

	sysex[16] = 0xf7;

	/* Every SysEx length the pedal sends, with text in between. */
	for (int len = 3; len <= 17; len++) {
		struct bridge b = {0};
		struct line l = {0};

		for (int i = 5; i < len - 1; i++) {
			sysex[i] = i;
		}
		sysex[len - 1] = 0xf7;
		put_midi(&l, sysex, len, true);
		put_midi(&l, cc, 3, true);
		feed_bridge(&b, &l);

		int n = take(&b, midi);

		CHECK(n == len + 3 && memcmp(midi, sysex, len) == 0 && memcmp(&midi[len], cc, 3) == 0,
		      "SysEx of %d then a controller", len);
		CHECK(b.text > 0 && b.text == l.n - 2 * (len + 3), "text sorted out: %d", b.text);
		sysex[len - 1] = 0;
	}
}

static void test_queue(void)
{
	struct bridge b = {0};
	uint8_t midi[256];
	int n;

	/* The computer doesn't read for a while: it gets only the newest value. */
	for (int v = 0; v < 128; v++) {
		struct line l = {0};

		put_midi(&l, (uint8_t[]){0xb0, 11, v}, 3, false);
		feed_bridge(&b, &l);
	}
	n = take(&b, midi);
	CHECK(n == 3 && midi[2] == 127, "newest value only: %d bytes, value %d", n, midi[2]);
	CHECK(take(&b, midi) == 0, "then nothing");

	/* Another controller doesn't replace it. */
	struct line two = {0};

	put_midi(&two, (uint8_t[]){0xb0, 11, 5, 0xb0, 1, 6}, 6, false);
	feed_bridge(&b, &two);
	n = take(&b, midi);
	CHECK(n == 6 && midi[2] == 5 && midi[5] == 6, "two controllers, both kept");

	/* A packet in the middle of a SysEx: the controller waits for its end. */
	struct line first = {0}, rest = {0};

	put_midi(&first, (uint8_t[]){0xb0, 11, 9, 0xf0, 0x7d, 1, 2}, 7, false);
	put_midi(&rest, (uint8_t[]){3, 4, 0xf7}, 3, false);
	feed_bridge(&b, &first);
	n = take(&b, midi);
	CHECK(n == 3 && midi[0] == 0xf0, "first part of the SysEx alone");
	feed_bridge(&b, &rest);
	n = take(&b, midi);
	CHECK(n == 7 && midi[3] == 0xf7 && midi[4] == 0xb0 && midi[6] == 9, "rest, then the controller");

	/* Too many SysEx messages: whole ones are dropped, and the value still gets through. */
	for (int i = 0; i < 20; i++) {
		struct line l = {0};

		put_midi(&l, (uint8_t[]){0xf0, 0x7d, i, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 0xf7}, 17, false);
		feed_bridge(&b, &l);
	}
	struct line late = {0};

	put_midi(&late, (uint8_t[]){0xb0, 11, 77}, 3, false);
	feed_bridge(&b, &late);
	n = take(&b, midi);
	CHECK(n % 17 == 3 && n > 17 && midi[n - 1] == 77, "whole messages and the value: %d bytes", n);
}

/* ---- Computer to pedal ---- */

static int calibrations, sysex_count, last_sysex_len;

static void on_channel(uint8_t status, uint8_t d1, uint8_t d2)
{
	calibrations += status == 0x9f && d1 == 0 && d2 == 100;
}

static void on_sysex(const uint8_t *data, size_t len)
{
	sysex_count += data[0] == 0x7d;
	last_sysex_len = len;
}

static void test_to_pedal(void)
{
	static const struct midi_rx_handlers handlers = {on_channel, on_sysex};
	static const uint8_t events[][4] = {
		{0x0f, 0xf8, 0, 0},            /* clock: not passed on */
		{0x09, 0x9f, 0, 100},          /* calibrate */
		{0x04, 0xf0, 0x7d, 'T'},       /* SysEx in three events */
		{0x0f, 0xf8, 0, 0},
		{0x04, 'P', 2, 8},
		{0x07, 2, 44, 0xf7},
		{0x05, 0xf6, 0, 0},            /* tune request, ignored by the pedal */
		{0x09, 0x9f, 0, 0},            /* note off */
	};
	struct link_decoder d = {0};
	struct midi_rx rx;
	int sent = 0;

	midi_rx_reset(&rx);
	for (size_t i = 0; i < sizeof(events) / 4; i++) {
		for (int j = 0; j < midi_event_length(events[i]); j++) {
			uint8_t link[2];

			link_encode(events[i][1 + j], link);
			for (int k = 0; k < 2; k++) {
				int b = link_decode(&d, link[k]);

				if (b >= 0) {
					midi_rx_byte(&rx, &handlers, b);
					sent++;
				}
			}
			link_decode(&d, LINK_UP); /* a beat between bytes changes nothing */
		}
	}
	CHECK(calibrations == 1, "calibrate note arrives once, got %d", calibrations);
	CHECK(sysex_count == 1 && last_sysex_len == 7, "SysEx arrives whole, %d of length %d", sysex_count,
	      last_sysex_len);
	CHECK(sent == 16, "no clock on the line, %d bytes", sent);
}

/* ---- Descriptors ---- */

bool usb_cdc_handle_request(usb_request_t *request)
{
	(void)request;
	return false;
}

bool usb_winusb_handle_request(usb_request_t *request)
{
	(void)request;
	return false;
}

static void test_descriptors(void)
{
	const uint8_t *p = (const uint8_t *)&usb_configuration_hierarchy;
	int total = p[2] | p[3] << 8, interfaces = 0, declared = 0, endpoints = 0, midi_start = 0;
	bool in_use[2][8] = {{false}};
	int jacks_seen = 0;

	CHECK(total == sizeof(usb_configuration_hierarchy), "total length %d", total);
	for (int i = 0; i < total; i += p[i]) {
		const uint8_t *d = &p[i];

		CHECK(d[0] >= 2 && i + d[0] <= total, "length at %d", i);
		if (d[0] < 2) {
			return;
		}
		if (d[1] == 4) { /* interface */
			CHECK(endpoints == declared, "interface %d has %d endpoints, says %d", interfaces - 1,
			      endpoints, declared);
			CHECK(d[2] == interfaces, "interface %d numbered %d", interfaces, d[2]);
			interfaces++;
			declared = d[4];
			endpoints = 0;
		} else if (d[1] == 5) { /* endpoint */
			int n = d[2] & 0x0f, dir = d[2] >> 7;

			CHECK(n > 0 && n < 8 && !in_use[dir][n], "endpoint %02x", d[2]);
			CHECK((d[4] | d[5] << 8) == 64, "packet size of %02x", d[2]);
			in_use[dir][n] = true;
			endpoints++;
		} else if (d[1] == 0x24 && interfaces == USB_INTF_MIDI + 1) {
			if (d[2] == 1) {
				midi_start = i;
			} else {
				CHECK(!(jacks_seen & 1 << d[4]), "jack %d twice", d[4]);
				jacks_seen |= 1 << d[4];
			}
		} else if (d[1] == 0x25) {
			CHECK(jacks_seen & 1 << d[4], "endpoint for unknown jack %d", d[4]);
		}
		if (d[1] == 11 && midi_start) { /* the console's association follows the MIDI part */
			int len = p[midi_start + 5] | p[midi_start + 6] << 8;

			CHECK(midi_start + len == i, "MIDI class length %d, is %d", len, i - midi_start);
		}
	}
	CHECK(endpoints == declared, "last interface's endpoints");
	CHECK(interfaces == p[4], "%d interfaces, says %d", interfaces, p[4]);
	CHECK(jacks_seen == 0x1e, "jacks 1-4");
	CHECK(strcmp(usb_strings[usb_device_descriptor.iProduct], "Toe Pedal") == 0, "name");
	CHECK(strstr(usb_strings[usb_configuration_hierarchy.bulk_interface.iInterface], "CMSIS-DAP"),
	      "OpenOCD needs CMSIS-DAP in the debugger's name");
	CHECK(usb_msos_descriptor_set.subset.header.bFirstInterface == USB_INTF_BULK, "WinUSB on the debugger");
}

int main(void)
{
	srand(1);
	test_link();
	test_to_computer();
	test_queue();
	test_to_pedal();
	test_descriptors();
	return report();
}
