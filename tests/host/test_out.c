/* Host tests for where controller values go: USB first or both at once, busy connections, and joining late. */
#include <errno.h>
#include <stdlib.h>

#include "ble_midi.h"
#include "check.h"
#include "midi_out.h"
#include "usb_midi.h"

/* A pretend connection that records what it was sent. */
struct link {
	bool up;
	bool busy;
	int last;
	int sent;
};

static struct link usb, ble, ble2;

static int link_send(struct link *l, uint8_t value)
{
	if (!l->up) {
		return -ENOTCONN;
	}
	if (l->busy) {
		return -EBUSY;
	}
	l->last = value;
	l->sent++;
	return 0;
}

bool usb_midi_connected(void) { return usb.up; }
int usb_midi_send_cc(uint8_t channel, uint8_t cc, uint8_t value)
{
	CHECK(channel == 2 && cc == 11, "channel and controller");
	return link_send(&usb, value);
}
int usb_midi_send_sysex(const uint8_t *data, size_t len)
{
	(void)len;
	return link_send(&usb, data[0]);
}
unsigned int ble_midi_listening(void) { return ble.up | ble2.up << 1; }
int ble_midi_send_cc(int link, uint8_t channel, uint8_t cc, uint8_t value)
{
	CHECK(channel == 2 && cc == 11, "channel and controller");
	return link_send(link ? &ble2 : &ble, value);
}
int ble_midi_send_sysex(int link, const uint8_t *data, size_t len)
{
	(void)len;
	return link_send(link ? &ble2 : &ble, data[0]);
}

static bool poll(bool both)
{
	return midi_out_poll(both, 2, 11);
}

/* Polls with these connections, then forgets what was sent. */
static void start(bool usb_up, bool ble_up, bool both, uint8_t value)
{
	usb = (struct link){.up = usb_up};
	ble = (struct link){.up = ble_up};
	ble2 = (struct link){0};
	poll(both);
	midi_out_set_value(value);
	CHECK(poll(both), "nothing waiting after a free poll");
	usb.sent = ble.sent = 0;
}

static void test_before_first_value(void)
{
	usb.up = ble.up = true;
	CHECK(poll(true) && usb.sent == 0 && ble.sent == 0, "nothing to send before the first value");
}

static void test_usb_only(void)
{
	start(true, true, false, 10);
	midi_out_set_value(20);
	CHECK(poll(false) && usb.last == 20 && usb.sent == 1, "USB gets it once");
	CHECK(ble.sent == 0, "Bluetooth gets nothing while USB is in use");
	CHECK(poll(false) && usb.sent == 1, "not sent again");

	usb.up = false;
	CHECK(poll(false) && ble.last == 20 && ble.sent == 1, "Bluetooth takes over with the current value");
	usb.up = true;
	CHECK(poll(false) && usb.sent == 2 && usb.last == 20 && ble.sent == 1, "and USB takes it back");
}

static void test_both(void)
{
	start(true, true, true, 10);
	midi_out_set_value(30);
	CHECK(poll(true) && usb.last == 30 && ble.last == 30 && usb.sent == 1 && ble.sent == 1, "both get it once");

	usb.up = false;
	midi_out_set_value(31);
	CHECK(poll(true) && ble.last == 31 && ble.sent == 2 && usb.sent == 1, "Bluetooth goes on without USB");
	usb.up = true;
	CHECK(poll(true) && usb.last == 31 && usb.sent == 2 && ble.sent == 2, "only the one that joined gets it again");
}

static void test_two_bluetooth(void)
{
	start(false, true, false, 70);
	ble2.up = true;
	CHECK(poll(false) && ble2.last == 70 && ble2.sent == 1 && ble.sent == 0, "the second gets the current value");
	midi_out_set_value(71);
	CHECK(poll(false) && ble.last == 71 && ble2.last == 71, "both follow");
	ble.busy = true;
	midi_out_set_value(72);
	CHECK(!poll(false) && ble2.last == 72 && ble.last == 71, "a stalled one doesn't hold up the other");
	usb.up = true;
	CHECK(poll(false) && usb.last == 72, "USB takes over from both");
	midi_out_set_value(73);
	CHECK(poll(false) && ble.last == 71 && ble2.last == 72, "and they get nothing meanwhile");
}

static void test_switching_the_setting(void)
{
	start(true, true, false, 40);
	CHECK(poll(true) && ble.last == 40 && ble.sent == 1 && usb.sent == 0, "turning it on updates Bluetooth");
	midi_out_set_value(41);
	CHECK(poll(false) && usb.last == 41 && ble.last == 40, "turning it off stops Bluetooth");
}

static void test_busy(void)
{
	start(true, true, true, 50);
	ble.busy = true;
	for (int v = 51; v <= 60; v++) {
		midi_out_set_value(v);
		CHECK(!poll(true), "Bluetooth is waiting");
		CHECK(usb.last == v, "a busy Bluetooth doesn't hold up USB");
	}
	CHECK(!poll(true) && usb.sent == 10, "USB isn't sent the same value again meanwhile");
	ble.busy = false;
	CHECK(poll(true) && ble.last == 60 && ble.sent == 1, "then Bluetooth gets only the newest");

	ble.busy = true;
	midi_out_set_value(61);
	CHECK(!poll(true), "waiting again");
	ble.up = false;
	CHECK(poll(true), "a connection that goes away isn't waited for");
}

/* Whatever happens, everyone who should have the value ends up with it, and nobody else gets any. */
static void test_random(void)
{
	bool both = false;
	int value = 64;

	start(true, true, both, value);
	for (int i = 0; i < 200000; i++) {
		int ble_before = ble.sent + ble2.sent;

		switch (rand() % 14) {
		case 0: usb.up = !usb.up; break;
		case 1: ble.up = !ble.up; break;
		case 2: both = !both; break;
		case 3: usb.busy = rand() % 2; break;
		case 4: ble.busy = rand() % 2; break;
		case 12: ble2.up = !ble2.up; break;
		case 13: ble2.busy = rand() % 2; break;
		case 5: case 6: case 7: value = rand() % 128; midi_out_set_value(value); break;
		}

		bool done = poll(both);
		bool ble_allowed = both || !usb.up;
		bool ble_wanted = ble.up && ble_allowed, ble2_wanted = ble2.up && ble_allowed;

		CHECK(ble_allowed || ble.sent + ble2.sent == ble_before, "Bluetooth got a value it shouldn't");
		CHECK(!usb.up || usb.last == value || (!done && usb.busy), "USB has the value or waits");
		CHECK(!ble_wanted || ble.last == value || (!done && ble.busy), "Bluetooth has the value or waits");
		CHECK(!ble2_wanted || ble2.last == value || (!done && ble2.busy), "so does the second");
	}
}

static void test_sysex(void)
{
	const uint8_t msg = 7;

	start(true, true, true, 0);
	CHECK(midi_out_sysex(MIDI_ROUTE_USB, &msg, 1) == 0 && usb.sent == 1 && ble.sent == 0, "answer over USB only");
	CHECK(midi_out_sysex(MIDI_ROUTE_BLUETOOTH(0), &msg, 1) == 0 && ble.sent == 1, "answer over Bluetooth only");
	ble2.up = true;
	CHECK(midi_out_sysex(MIDI_ROUTE_BLUETOOTH(1), &msg, 1) == 0 && ble2.sent == 1 && ble.sent == 1,
	      "answer to the second device only");
	CHECK(midi_out_sysex(MIDI_ROUTE_NONE, &msg, 1) == -ENOTCONN, "nobody asked");
}

int main(void)
{
	srand(1);
	test_before_first_value();
	test_usb_only();
	test_both();
	test_two_bluetooth();
	test_switching_the_setting();
	test_busy();
	test_random();
	test_sysex();
	return report();
}
