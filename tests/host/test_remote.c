/* Host tests for MIDI from the host: the BLE-MIDI packet parser and the SysEx protocol. */
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "midi_rx.h"
#include "params.h"
#include "remote_proto.h"

/* What the handlers received, as text: "9f 00 7f; [7d 54]; ". */
static char got[512];

static void add(const char *fmt, int v)
{
	size_t n = strlen(got);

	snprintf(got + n, sizeof(got) - n, fmt, v);
}

static void on_channel(uint8_t status, uint8_t d1, uint8_t d2)
{
	add("%02x ", status);
	add("%02x ", d1);
	add("%02x; ", d2);
}

static void on_sysex(const uint8_t *data, size_t len)
{
	strcat(got, "[");
	for (size_t i = 0; i < len; i++) {
		add(i ? " %02x" : "%02x", data[i]);
	}
	strcat(got, "]; ");
}

static const struct midi_rx_handlers handlers = {on_channel, on_sysex};

/* Parses packets written as hex, separated by '|', and compares what came out. */
static void expect(const char *name, const char *packets, const char *want)
{
	struct midi_rx rx;
	uint8_t buf[128];
	size_t len = 0;

	midi_rx_reset(&rx);
	got[0] = '\0';
	for (const char *p = packets;; p++) {
		if (*p == '|' || *p == '\0') {
			midi_rx_packet(&rx, &handlers, buf, len);
			len = 0;
			if (*p == '\0') {
				break;
			}
		} else if (*p != ' ') {
			buf[len++] = strtol((char[]){p[0], p[1], '\0'}, NULL, 16);
			p++;
		}
	}
	CHECK(strcmp(got, want) == 0, "%s: got \"%s\", want \"%s\"", name, got, want);
}

static void test_parser(void)
{
	expect("note", "80 80 9f 00 7f", "9f 00 7f; ");
	expect("two messages", "80 80 9f 00 7f 81 9f 01 40", "9f 00 7f; 9f 01 40; ");
	expect("running status", "80 80 9f 00 7f 01 40", "9f 00 7f; 9f 01 40; ");
	expect("running status with timestamp", "80 80 9f 00 7f 81 01 40", "9f 00 7f; 9f 01 40; ");
	expect("one data byte", "80 80 c0 05 81 9f 00 7f", "c0 05 00; 9f 00 7f; ");
	expect("clock between", "80 80 f8 80 9f 00 7f", "9f 00 7f; ");
	expect("clock inside a note", "80 80 9f 00 81 f8 7f", "9f 00 7f; ");
	expect("song position ignored", "80 80 f2 01 02 81 9f 00 7f", "9f 00 7f; ");
	expect("cut-off note is dropped", "80 80 9f 00|80 80 7f 01", "");

	expect("sysex", "80 80 f0 7d 54 80 f7", "[7d 54]; ");
	expect("sysex over two packets", "80 80 f0 7d|80 54 50 80 f7", "[7d 54 50]; ");
	expect("sysex over three packets", "80 80 f0 7d|80 54|80 50 80 f7", "[7d 54 50]; ");
	expect("F7 alone in a packet", "80 80 f0 7d 54|80 80 f7", "[7d 54]; ");
	expect("clock inside sysex", "80 80 f0 7d 80 f8 54 80 f7", "[7d 54]; ");
	expect("sysex then note", "80 80 f0 7d 80 f7 80 9f 00 7f", "[7d]; 9f 00 7f; ");
	expect("F7 without a timestamp", "80 80 f0 7d 54 f7", "[7d 54]; ");
	expect("unfinished sysex, then a note", "80 80 f0 7d|80 80 9f 00 7f 80 f7", "9f 00 7f; ");
	/* The timestamp byte can have the same value as a status byte. */
	expect("timestamps that look like status", "80 f7 f0 7d 54 f0 f7|80 9f 9f 00 7f",
	       "[7d 54]; 9f 00 7f; ");

	expect("too short", "80", "");
	expect("empty", "", "");
	expect("no header bit", "00 80 9f 00 7f", "");
	expect("oversized sysex dropped, next one fine",
	       "80 80 f0 01 02 03 04 05 06 07 08 09 0a 0b 0c 0d 0e 0f 10|"
	       "80 01 02 03 04 05 06 07 08 09 0a 0b 0c 0d 0e 0f 10 11 80 f7|80 80 f0 7d 80 f7",
	       "[7d]; ");
}

/* Random bytes must not crash it or produce anything malformed. Run with sanitizers. */
static void null_channel(uint8_t status, uint8_t d1, uint8_t d2)
{
	CHECK(status >= 0x80 && status < 0xf0 && d1 < 0x80 && d2 < 0x80, "bad message from noise");
}

static void null_sysex(const uint8_t *data, size_t len)
{
	struct remote_cmd cmd;

	CHECK(len <= MIDI_RX_SYSEX_MAX, "sysex too long");
	(void)remote_decode(data, len, &cmd);
}

static void test_noise(void)
{
	static const struct midi_rx_handlers h = {null_channel, null_sysex};
	struct midi_rx rx;

	midi_rx_reset(&rx);
	for (int i = 0; i < 200000; i++) {
		uint8_t buf[40];
		size_t len = rand() % (sizeof(buf) + 1);

		for (size_t j = 0; j < len; j++) {
			int r = rand();

			buf[j] = r % 8 == 0 ? 0xf0 : (r % 8 == 1 ? 0xf7 : (r >> 8) & 0xff);
		}
		midi_rx_packet(&rx, &h, buf, len);
	}
}

static void test_decode(void)
{
	struct remote_cmd c;
	const uint8_t set[] = {0x7d, 'T', 'P', REMOTE_SET, PARAM_SWIVEL_DPS, 300 >> 7, 300 & 0x7f};
	const uint8_t cal[] = {0x7d, 'T', 'P', REMOTE_CALIBRATE};
	const uint8_t other[] = {0x7e, 'T', 'P', REMOTE_CALIBRATE};
	const uint8_t bad_param[] = {0x7d, 'T', 'P', REMOTE_SET, PARAM_COUNT, 0, 1};
	const uint8_t reply[] = {0x7d, 'T', 'P', 0x40, 1};

	CHECK(remote_decode(set, sizeof(set), &c) && c.type == REMOTE_SET &&
		      c.param == PARAM_SWIVEL_DPS && c.value == 300, "set");
	CHECK(!remote_decode(set, sizeof(set) - 1, &c), "short set");
	CHECK(remote_decode(cal, sizeof(cal), &c) && c.type == REMOTE_CALIBRATE, "calibrate");
	const uint8_t all[] = {0x7d, 'T', 'P', REMOTE_DISCONNECT_ALL, 0};
	const uint8_t forget[] = {0x7d, 'T', 'P', REMOTE_FORGET, 3, 0x12, 0x34};
	const uint8_t bad_slot[] = {0x7d, 'T', 'P', REMOTE_DISCONNECT, HOST_SLOTS, 0, 1};

	CHECK(remote_decode(all, 4, &c) && c.type == REMOTE_DISCONNECT_ALL, "disconnect all");
	CHECK(!remote_decode(all, 5, &c), "disconnect all with extra data");
	CHECK(remote_decode(forget, 7, &c) && c.type == REMOTE_FORGET && c.slot == 3 && c.tag == (0x12 << 7 | 0x34),
	      "forget one");
	CHECK(!remote_decode(forget, 4, &c), "forget without a device");
	CHECK(!remote_decode(bad_slot, 7, &c), "no such slot");
	CHECK(!remote_decode(cal, 3, &c), "no command");
	CHECK(!remote_decode(other, sizeof(other), &c), "another maker's message");
	CHECK(!remote_decode(bad_param, sizeof(bad_param), &c), "unknown parameter");
	CHECK(!remote_decode(reply, sizeof(reply), &c), "own reply looped back");
}

static void test_identity(void)
{
	const uint8_t all[] = {0x7e, 0x7f, 6, 1}, zero[] = {0x7e, 0, 6, 1}, other[] = {0x7e, 5, 6, 1};
	const uint8_t want[] = {0x7e, 0, 6, 2, 0x7d, 'T', 'P', 1, 0, REMOTE_PROTO_VERSION, 0, 0, REMOTE_OVER_USB};
	uint8_t buf[REMOTE_MSG_MAX];
	struct remote_cmd c;

	CHECK(remote_is_identity_request(all, 4) && remote_is_identity_request(zero, 4), "asked");
	CHECK(!remote_is_identity_request(other, 4), "another device asked");
	CHECK(!remote_is_identity_request(all, 3), "cut short");
	CHECK(!remote_decode(all, 4, &c), "not one of the pedal's own messages");
	CHECK(remote_encode_identity(buf, REMOTE_OVER_USB) == sizeof(want) && memcmp(buf, want, sizeof(want)) == 0,
	      "identity bytes");
	CHECK(!remote_is_identity_request(buf, sizeof(want)), "own answer looped back");
}

/* DEVICE and NAME messages put back together as the settings page does. */
static void test_devices(void)
{
	static const char *const names[] = {"", "iPhone", "MacBook", "Zo\xc3\xab\xe2\x80\x99s MacBook Pr\xc3\xb6", "abcdefghijklmnopqrstuvwxyzA"};
	uint8_t buf[REMOTE_MSG_MAX];

	for (unsigned int n = 0; n < sizeof(names) / sizeof(names[0]); n++) {
		struct host h = {.used = true, .paired = true, .connected = true, .addr = {1, 2, 3, 4, 5, 6, n}};
		char got[64] = "";
		int parts, at = 0;

		CHECK(strlen(names[n]) < HOST_NAME_MAX, "test name fits");
		strcpy(h.name, names[n]);
		CHECK(remote_encode_device(buf, 9, &h, true) == 8 && buf[4] == 9 && buf[5] == 7, "device");
		CHECK((buf[6] << 7 | buf[7]) == host_tag(&h), "tag");
		parts = remote_name_parts(&h);
		CHECK(parts * REMOTE_NAME_PART <= HOST_NAME_MAX, "parts");
		for (int part = 0; part < parts; part++) {
			CHECK(remote_encode_name(buf, 9, &h, part) == 14 && buf[4] == 9 && buf[5] == part, "name");
			for (int i = 0; i < REMOTE_NAME_PART; i++) {
				CHECK(!(buf[6] & 0x80) && !(buf[7 + i] & 0x80), "only 7-bit data");
				got[at++] = buf[7 + i] | ((buf[6] >> i & 1) << 7);
			}
		}
		CHECK(strcmp(got, names[n]) == 0, "name %u comes back", n);
	}

	const struct host empty = {0};

	CHECK(remote_encode_device(buf, 0, &empty, false) == 8 && buf[5] == 0, "empty slot");
	CHECK(remote_encode_visibility(buf, 2) == 5 && buf[3] == 0x46 && buf[4] == 2, "visibility");
}

static void test_params(void)
{
	struct pedal_cfg cfg, defaults;

	pedal_cfg_defaults(&defaults);
	for (int id = 0; id < PARAM_COUNT; id++) {
		struct param_range r = param_ranges[id];
		uint16_t def = param_get(&defaults, id);

		CHECK(r.min < r.max && r.max < 1 << 14, "range of %d", id);
		CHECK(def >= r.min && def <= r.max, "default of %d in range", id);
		cfg = defaults;
		CHECK(!param_set(&cfg, id, r.max + 1) && param_get(&cfg, id) == def, "%d above max", id);
		CHECK(r.min == 0 || !param_set(&cfg, id, r.min - 1), "%d below min", id);
		CHECK(param_set(&cfg, id, r.max) && param_get(&cfg, id) == r.max, "%d max", id);
		CHECK(param_set(&cfg, id, r.min) && param_get(&cfg, id) == r.min, "%d min", id);
		for (int other = 0; other < PARAM_COUNT; other++) {
			CHECK(other == id || param_get(&cfg, other) == param_get(&defaults, other),
			      "setting %d changed %d", id, other);
		}
	}

	cfg = defaults;
	cfg.cal_valid = true;
	cfg.cal.rest.x = 0.5f;
	cfg.cc = 1;
	params_reset(&cfg);
	CHECK(cfg.cal_valid && cfg.cal.rest.x == 0.5f && cfg.cc == 11, "reset keeps the calibration");
}

static void test_encode(void)
{
	struct pedal_cfg cfg;
	uint8_t buf[REMOTE_MSG_MAX];
	struct remote_status st = {
		.flags = 0x1f, .result = CAL_RESULT_FAILED, .live = -1, .out = 127,
		.angle_deg = -14.9f, .travel_deg = 29.8f, .swivel_dps = -412.0f,
	};
	const uint8_t want_param[] = {0x7d, 'T', 'P', 0x41, PARAM_FUSION, 2, 44, 0, 50, 15, 80};
	const uint8_t want_status[] = {0x7d, 'T', 'P', 0x42, 0x1f, 2, 0, 127,
				       8043 >> 7, 8043 & 0x7f, 2, 42, 3, 28};
	size_t len;

	pedal_cfg_defaults(&cfg);
	CHECK(remote_encode_info(buf) == 5, "info length");
	len = remote_encode_param(buf, &cfg, PARAM_FUSION);
	CHECK(len == sizeof(want_param) && memcmp(buf, want_param, len) == 0, "param bytes");
	len = remote_encode_status(buf, &st);
	CHECK(len == sizeof(want_status) && memcmp(buf, want_status, len) == 0, "status bytes");

	const struct battery_gauge battery = {.state = BATTERY_CHARGING, .mv = 3951.4f, .percent = 70};
	const uint8_t want_battery[] = {0x7d, 'T', 'P', 0x43, BATTERY_CHARGING, 70, 3951 >> 7, 3951 & 0x7f};

	len = remote_encode_battery(buf, &battery);
	CHECK(len == sizeof(want_battery) && memcmp(buf, want_battery, len) == 0, "battery bytes");
}

int main(void)
{
	srand(1);
	test_parser();
	test_noise();
	test_decode();
	test_identity();
	test_devices();
	test_params();
	test_encode();
	return report();
}
