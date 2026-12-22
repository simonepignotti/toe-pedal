#include "remote.h"

#include <math.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

#include "app.h"
#include "battery.h"
#include "ble_hosts.h"
#include "ble_midi.h"
#include "midi_out.h"
#include "params.h"
#include "remote_proto.h"

LOG_MODULE_REGISTER(remote, LOG_LEVEL_INF);

#define NOTE_ON_CHANNEL_16 0x9f
#define NOTE_CALIBRATE 0
#define NOTE_FREEZE 1
#define WATCH_MS 3000
#define STATUS_PERIOD_MS 50

/* Messages waiting to go out: one bit per parameter, then the others. */
#define SEND_ALL_PARAMS BIT_MASK(PARAM_COUNT)
#define SEND_INFO BIT(PARAM_COUNT)
#define SEND_BATTERY BIT(PARAM_COUNT + 1)
#define SEND_VISIBILITY BIT(PARAM_COUNT + 2)

static atomic_t to_send;
static atomic_t watching;
static atomic_t watch_until;
static atomic_t devices_to_send; /* one bit per slot, after the ones above */
static atomic_t reply_route; /* route of the last SysEx request */
static atomic_t identify;    /* routes that asked for the identity; apart, so asking doesn't move live data */

static void on_channel_message(uint8_t status, uint8_t d1, uint8_t d2)
{
	if (status != NOTE_ON_CHANNEL_16 || d2 == 0) {
		return; /* velocity 0 is a note off */
	}
	if (d1 == NOTE_CALIBRATE) {
		app_start_calibration();
	} else if (d1 == NOTE_FREEZE) {
		app_toggle_freeze();
	}
}

static void on_sysex(unsigned int route, const uint8_t *data, size_t len)
{
	struct remote_cmd cmd;

	if (remote_is_identity_request(data, len)) {
		atomic_or(&identify, route);
		return;
	}
	if (!remote_decode(data, len, &cmd)) {
		return;
	}
	atomic_set(&reply_route, route);

	switch (cmd.type) {
	case REMOTE_GET:
		atomic_or(&to_send, SEND_INFO | SEND_ALL_PARAMS | SEND_BATTERY | SEND_VISIBILITY);
		atomic_or(&devices_to_send, BIT_MASK(HOST_SLOTS));
		break;
	case REMOTE_SET:
		param_set(cfg_lock(), cmd.param, cmd.value);
		cfg_unlock_save_later();
		atomic_or(&to_send, BIT(cmd.param));
		break;
	case REMOTE_CALIBRATE:
		app_start_calibration();
		break;
	case REMOTE_WATCH:
		atomic_set(&watch_until, k_uptime_get_32() + WATCH_MS);
		atomic_set(&watching, 1);
		break;
	case REMOTE_FREEZE:
		app_toggle_freeze();
		break;
	case REMOTE_DEFAULTS:
		params_reset(cfg_lock());
		cfg_unlock_save_later();
		atomic_or(&to_send, SEND_ALL_PARAMS);
		break;
	case REMOTE_DISCONNECT_ALL:
		ble_hosts_disconnect_all();
		break;
	case REMOTE_DISCONNECT:
		ble_hosts_disconnect(cmd.slot, cmd.tag);
		break;
	case REMOTE_FORGET:
		ble_hosts_forget(cmd.slot, cmd.tag);
		break;
	case REMOTE_OPEN:
		ble_hosts_open();
		break;
	}
}

static void on_bluetooth_0_sysex(const uint8_t *data, size_t len)
{
	on_sysex(MIDI_ROUTE_BLUETOOTH(0), data, len);
}

static void on_bluetooth_1_sysex(const uint8_t *data, size_t len)
{
	on_sysex(MIDI_ROUTE_BLUETOOTH(1), data, len);
}

static void on_usb_sysex(const uint8_t *data, size_t len)
{
	on_sysex(MIDI_ROUTE_USB, data, len);
}

static const struct midi_rx_handlers bluetooth_0 = {
	.channel = on_channel_message,
	.sysex = on_bluetooth_0_sysex,
};

static const struct midi_rx_handlers bluetooth_1 = {
	.channel = on_channel_message,
	.sysex = on_bluetooth_1_sysex,
};

const struct midi_rx_handlers *const remote_bluetooth_handlers[BLE_MIDI_LINKS] = {&bluetooth_0, &bluetooth_1};

const struct midi_rx_handlers remote_usb_handlers = {
	.channel = on_channel_message,
	.sysex = on_usb_sysex,
};

/* Queues what changed since the last call, so changes from the shell reach the host too. */
static void queue_changes(const struct pedal_cfg *cfg)
{
	static uint16_t last[PARAM_COUNT];
	static struct battery_gauge last_battery;
	struct battery_status battery;

	for (int id = 0; id < PARAM_COUNT; id++) {
		uint16_t value = param_get(cfg, id);

		if (value != last[id]) {
			last[id] = value;
			atomic_or(&to_send, BIT(id));
		}
	}

	battery_get(&battery);
	if (battery.gauge.state != last_battery.state || battery.gauge.percent != last_battery.percent) {
		last_battery = battery.gauge;
		atomic_or(&to_send, SEND_BATTERY);
	}

	uint32_t devices = ble_hosts_take_changed();

	if (devices & BLE_HOSTS_VISIBILITY_CHANGED) {
		atomic_or(&to_send, SEND_VISIBILITY);
	}
	atomic_or(&devices_to_send, devices & BIT_MASK(HOST_SLOTS));
}

static void send_identity(unsigned int route, uint8_t connection)
{
	uint8_t buf[REMOTE_MSG_MAX];

	if (!(atomic_get(&identify) & route)) {
		return;
	}
	/* Cleared first, so a request that arrives while this one goes out isn't lost. */
	atomic_and(&identify, ~route);
	if (midi_out_sysex(route, buf, remote_encode_identity(buf, connection)) == -EBUSY) {
		atomic_or(&identify, route);
	}
}

/* Sends the next message about a device: DEVICE, then its NAME in parts. Returns false when there was none. */
static bool send_device(void)
{
	static int slot = -1, part; /* the one being sent; part -1 is DEVICE */
	uint8_t buf[REMOTE_MSG_MAX];
	struct host h;
	size_t len;

	if (slot < 0) {
		uint32_t waiting = atomic_get(&devices_to_send);

		if (waiting == 0) {
			return false;
		}
		slot = find_lsb_set(waiting) - 1;
		part = -1;
	}
	if (part < 0) {
		atomic_and(&devices_to_send, ~BIT(slot)); /* first, so a change from here on sends it again */
	}

	unsigned int route = atomic_get(&reply_route);
	bool used = ble_hosts_get(slot, &h);

	if (part < 0) {
		len = remote_encode_device(buf, slot, &h,
					   used && h.connected && route == MIDI_ROUTE_BLUETOOTH(h.link));
	} else {
		len = remote_encode_name(buf, slot, &h, part);
	}

	int err = midi_out_sysex(route, buf, len);

	if (err == -EBUSY) {
		if (part < 0) {
			atomic_or(&devices_to_send, BIT(slot));
			slot = -1;
		}
	} else if (err) {
		atomic_clear(&devices_to_send);
		slot = -1;
	} else if (!used || ++part >= remote_name_parts(&h)) {
		slot = -1;
	}
	return true;
}

/* Sends one waiting message. Returns false when there was none. */
static bool send_waiting(const struct pedal_cfg *cfg)
{
	uint8_t buf[REMOTE_MSG_MAX];
	size_t len;
	uint32_t waiting = atomic_get(&to_send);
	uint32_t bit;

	if (waiting == 0) {
		return send_device();
	}
	if (waiting & SEND_INFO) {
		bit = SEND_INFO;
		len = remote_encode_info(buf);
	} else if (waiting & SEND_BATTERY) {
		struct battery_status battery;

		battery_get(&battery);
		bit = SEND_BATTERY;
		len = remote_encode_battery(buf, &battery.gauge);
	} else if (waiting & SEND_VISIBILITY) {
		bit = SEND_VISIBILITY;
		len = remote_encode_visibility(buf, ble_hosts_visibility());
	} else {
		int id = find_lsb_set(waiting) - 1;

		bit = BIT(id);
		len = remote_encode_param(buf, cfg, id);
	}

	/* Cleared first, so a request that arrives while this one goes out isn't lost. */
	atomic_and(&to_send, ~bit);

	int err = midi_out_sysex(atomic_get(&reply_route), buf, len);

	if (err == -EBUSY) {
		atomic_or(&to_send, bit);
	} else if (err) {
		atomic_clear(&to_send); /* nobody is listening */
	}
	return true;
}

void remote_poll(const struct pedal_cfg *cfg, uint32_t now_ms, bool link_free)
{
	static float swivel_peak;
	static uint32_t next_status;
	bool watched = atomic_get(&watching);

	if (watched && (int32_t)(now_ms - (uint32_t)atomic_get(&watch_until)) >= 0) {
		atomic_set(&watching, 0);
		watched = false;
	}

	struct app_status st = {0};

	if (watched) {
		app_get_status(&st);
		swivel_peak = fmaxf(swivel_peak, fabsf(st.yaw_dps));
		queue_changes(cfg);
	}
	if (link_free) {
		send_identity(MIDI_ROUTE_USB, REMOTE_OVER_USB);
		for (int i = 0; i < BLE_MIDI_LINKS; i++) {
			send_identity(MIDI_ROUTE_BLUETOOTH(i), REMOTE_OVER_BLUETOOTH);
		}
	}
	if (!link_free || send_waiting(cfg) || !watched || (int32_t)(now_ms - next_status) < 0) {
		return;
	}

	uint8_t buf[REMOTE_MSG_MAX];
	struct remote_status out = {
		.flags = (st.ready ? STATUS_READY : 0) | (st.calibrating ? STATUS_CALIBRATING : 0) |
			 (st.cal_up ? STATUS_CAL_UP : 0) | (st.frozen ? STATUS_FROZEN : 0) |
			 (st.picking_up ? STATUS_PICKING_UP : 0),
		.result = st.cal_result,
		.live = st.live,
		.out = st.out,
		.angle_deg = st.angle_deg,
		.travel_deg = st.range_deg,
		.swivel_dps = swivel_peak,
	};

	if (midi_out_sysex(atomic_get(&reply_route), buf, remote_encode_status(buf, &out)) != -EBUSY) {
		swivel_peak = 0.0f;
		next_status = now_ms + STATUS_PERIOD_MS;
	}
}
