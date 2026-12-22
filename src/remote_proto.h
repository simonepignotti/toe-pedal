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
 *   07                 disconnect all Bluetooth devices, keeping their pairing
 *   08 slot tag(2)     disconnect one Bluetooth device
 *   09 slot tag(2)     forget one Bluetooth device, disconnecting it too
 *   0A                 let new Bluetooth devices find the pedal for two minutes
 *
 * Pedal to host:
 *   40 version         INFO: protocol version
 *   41 id value(2) min(2) max(2)   PARAM: see enum pedal_param
 *   42 flags result live out angle(2) travel(2) swivel(2)   STATUS
 *      flags: STATUS_* bits; result: enum cal_result of the last calibration since power-on;
 *      live, out: the value for the foot now, and the one sent; angle: 0.1 degrees from rest + 8192;
 *      travel: 0.1 degrees; swivel: the fastest since the last STATUS, deg/s
 *   43 state percent mv(2)   BATTERY: state is enum battery_state, 0 when there is no reading
 *   44 slot flags tag(2)     DEVICE: a paired or connected Bluetooth device; DEVICE_* bits, 0 when the slot is
 *                      empty. The tag goes back in requests, so they can't hit another device in that slot.
 *   45 slot part bits chars(7)   NAME: the device's name in UTF-8, 7 bytes at a time, ending with a 0. Bit i of
 *                      bits is the top bit of character i.
 *   46 visibility            VISIBILITY: enum ble_visibility, who can connect over Bluetooth now
 *
 * The pedal also answers the standard Identity Request, F0 7E 7F 06 01 F7, which is how the settings page
 * finds it among other MIDI devices, whatever the system calls its ports:
 *   F0 7E 00 06 02 7D 54 50 01 00 version 00 00 connection F7
 *      maker 7D, family "TP", model 1. The standard leaves the last four bytes to the maker: here the
 *      protocol version, and REMOTE_OVER_BLUETOOTH or REMOTE_OVER_USB for the way this answer goes out.
 *
 * Every pedal message fits the smallest Bluetooth packet, so none needs splitting.
 */
#ifndef REMOTE_PROTO_H
#define REMOTE_PROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "battery_gauge.h"
#include "host_table.h"
#include "params.h"

#define REMOTE_PROTO_VERSION 1
#define REMOTE_MSG_MAX 15 /* a 20-byte packet minus header, F0, F7 and two timestamps */

#define REMOTE_OVER_BLUETOOTH 1
#define REMOTE_OVER_USB 2

enum remote_cmd_type {
	REMOTE_GET = 0x01,
	REMOTE_SET = 0x02,
	REMOTE_CALIBRATE = 0x03,
	REMOTE_WATCH = 0x04,
	REMOTE_FREEZE = 0x05,
	REMOTE_DEFAULTS = 0x06,
	REMOTE_DISCONNECT_ALL = 0x07,
	REMOTE_DISCONNECT = 0x08,
	REMOTE_FORGET = 0x09,
	REMOTE_OPEN = 0x0a,
};

struct remote_cmd {
	enum remote_cmd_type type;
	enum pedal_param param; /* for REMOTE_SET, always a valid one */
	uint16_t value;
	uint8_t slot; /* for REMOTE_DISCONNECT and REMOTE_FORGET, always a valid one, with tag */
	uint16_t tag;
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
/* The standard question "who are you?", to every device or to device 0. */
bool remote_is_identity_request(const uint8_t *data, size_t len);
size_t remote_encode_identity(uint8_t *buf, uint8_t connection);
size_t remote_encode_info(uint8_t *buf);
size_t remote_encode_param(uint8_t *buf, const struct pedal_cfg *cfg, enum pedal_param id);
size_t remote_encode_status(uint8_t *buf, const struct remote_status *st);
size_t remote_encode_battery(uint8_t *buf, const struct battery_gauge *g);

enum {
	DEVICE_PAIRED = 1 << 0,
	DEVICE_CONNECTED = 1 << 1,
	DEVICE_ASKING = 1 << 2, /* the one this message goes to */
};

#define REMOTE_NAME_PART 7
/* How many NAME messages a name takes, with its final 0. */
int remote_name_parts(const struct host *h);
size_t remote_encode_device(uint8_t *buf, int slot, const struct host *h, bool asking);
size_t remote_encode_name(uint8_t *buf, int slot, const struct host *h, int part);
size_t remote_encode_visibility(uint8_t *buf, uint8_t visibility);

#endif
