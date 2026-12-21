/*
 * The pedal's SysEx messages. Plain C with no Zephyr dependencies.
 *
 * Between F0 and F7: 7D (non-commercial ID) 54 50 ("TP"), a message byte, then its data. Two-byte
 * values are 14-bit, high 7 bits first.
 *
 * Host to pedal:
 *   01                 get: the pedal answers with INFO, every PARAM and BATTERY
 *   02 id value(2)     set a parameter; the pedal answers with its PARAM, unchanged if out of range
 *   03                 start calibration
 *   04                 watch: send STATUS 20 times a second, and PARAM and BATTERY changes, for 3 s. Repeat to go on.
 *   05                 freeze or unfreeze
 *   06                 reset the settings, keeping the calibration
 *
 * Pedal to host:
 *   40 version         INFO: protocol version
 *   41 id value(2) min(2) max(2)   PARAM: see enum pedal_param
 *   42 flags result live out angle(2) travel(2) swivel(2)   STATUS
 *      flags: STATUS_* bits; result: enum cal_result of the last calibration since power-on;
 *      live, out: the value for the foot now, and the one sent; angle: 0.1 degrees from rest + 8192;
 *      travel: 0.1 degrees; swivel: the fastest since the last STATUS, deg/s
 *   43 state percent mv(2)   BATTERY: state is enum battery_state, 0 when there is no reading
 *
 * Every pedal message fits the smallest Bluetooth packet, so none needs splitting.
 */
#ifndef REMOTE_PROTO_H
#define REMOTE_PROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "battery_gauge.h"
#include "params.h"

#define REMOTE_PROTO_VERSION 1
#define REMOTE_MSG_MAX 15 /* a 20-byte packet minus header, F0, F7 and two timestamps */

enum remote_cmd_type {
	REMOTE_GET = 0x01,
	REMOTE_SET = 0x02,
	REMOTE_CALIBRATE = 0x03,
	REMOTE_WATCH = 0x04,
	REMOTE_FREEZE = 0x05,
	REMOTE_DEFAULTS = 0x06,
};

struct remote_cmd {
	enum remote_cmd_type type;
	enum pedal_param param; /* for REMOTE_SET, always a valid one */
	uint16_t value;
};

enum {
	STATUS_READY = 1 << 0, /* calibrated */
	STATUS_CALIBRATING = 1 << 1,
	STATUS_CAL_UP = 1 << 2, /* calibrating and waiting for toes up, otherwise for rest */
	STATUS_FROZEN = 1 << 3,
	STATUS_PICKING_UP = 1 << 4,
};

enum cal_result {
	CAL_RESULT_NONE,
	CAL_RESULT_OK,
	CAL_RESULT_FAILED,
};

struct remote_status {
	uint8_t flags;
	enum cal_result result;
	int live;
	int out;
	float angle_deg;
	float travel_deg;
	float swivel_dps;
};

/* Decodes a SysEx message without its F0 and F7. Returns false for anything not meant for the pedal. */
bool remote_decode(const uint8_t *data, size_t len, struct remote_cmd *out);

/* These write a message without F0 and F7 to buf, which holds REMOTE_MSG_MAX bytes, and return its length. */
size_t remote_encode_info(uint8_t *buf);
size_t remote_encode_param(uint8_t *buf, const struct pedal_cfg *cfg, enum pedal_param id);
size_t remote_encode_status(uint8_t *buf, const struct remote_status *st);
size_t remote_encode_battery(uint8_t *buf, const struct battery_gauge *g);

#endif
