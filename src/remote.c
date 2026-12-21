#include "remote.h"

#include <math.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

#include "app.h"
#include "battery.h"
#include "midi_out.h"
#include "params.h"
#include "remote_proto.h"

LOG_MODULE_REGISTER(remote, LOG_LEVEL_INF);

#define NOTE_ON_CHANNEL_16 0x9f
#define NOTE_CALIBRATE 0
#define NOTE_FREEZE 1
#define WATCH_MS 3000
#define STATUS_PERIOD_MS 50

/* Messages waiting to go out: one bit per parameter, then INFO and BATTERY. */
#define SEND_ALL_PARAMS BIT_MASK(PARAM_COUNT)
#define SEND_INFO BIT(PARAM_COUNT)
#define SEND_BATTERY BIT(PARAM_COUNT + 1)

static atomic_t to_send;
static atomic_t watching;
static atomic_t watch_until;
static atomic_t reply_route; /* enum midi_route of the last SysEx request */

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

static void on_sysex(enum midi_route route, const uint8_t *data, size_t len)
{
	struct remote_cmd cmd;

	if (!remote_decode(data, len, &cmd)) {
		return;
	}
	atomic_set(&reply_route, route);

	switch (cmd.type) {
	case REMOTE_GET:
		atomic_or(&to_send, SEND_INFO | SEND_ALL_PARAMS | SEND_BATTERY);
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
	}
}

static void on_bluetooth_sysex(const uint8_t *data, size_t len)
{
	on_sysex(MIDI_ROUTE_BLUETOOTH, data, len);
}

static void on_usb_sysex(const uint8_t *data, size_t len)
{
	on_sysex(MIDI_ROUTE_USB, data, len);
}

const struct midi_rx_handlers remote_bluetooth_handlers = {
	.channel = on_channel_message,
	.sysex = on_bluetooth_sysex,
};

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
}

/* Sends one waiting INFO, PARAM or BATTERY. Returns false when there was none. */
static bool send_waiting(const struct pedal_cfg *cfg)
{
	uint8_t buf[REMOTE_MSG_MAX];
	size_t len;
	uint32_t waiting = atomic_get(&to_send);
	uint32_t bit;

	if (waiting == 0) {
		return false;
	}
	if (waiting & SEND_INFO) {
		bit = SEND_INFO;
		len = remote_encode_info(buf);
	} else if (waiting & SEND_BATTERY) {
		struct battery_status battery;

		battery_get(&battery);
		bit = SEND_BATTERY;
		len = remote_encode_battery(buf, &battery.gauge);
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
