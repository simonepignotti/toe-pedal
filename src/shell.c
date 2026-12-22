/* 'pedal' shell commands on the serial console. Every setting change is saved right away. */
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <zephyr/shell/shell.h>

#include "app.h"
#include "battery.h"
#include "ble_hosts.h"
#include "ble_midi.h"
#include "midi_out.h"
#include "params.h"
#include "usb_midi.h"

static bool parse_long(const struct shell *sh, const char *arg, long lo, long hi, long *out)
{
	char *end;
	long v = strtol(arg, &end, 10);

	if (*arg == '\0' || *end != '\0' || v < lo || v > hi) {
		shell_error(sh, "expected a number from %ld to %ld", lo, hi);
		return false;
	}
	*out = v;
	return true;
}

static bool parse_on_off(const struct shell *sh, const char *arg, bool *out)
{
	if (strcmp(arg, "on") == 0) {
		*out = true;
	} else if (strcmp(arg, "off") == 0) {
		*out = false;
	} else {
		shell_error(sh, "expected on or off");
		return false;
	}
	return true;
}

static void print_battery(const struct shell *sh)
{
	static const char *const states[] = {
		[BATTERY_DISCHARGING] = "on battery",
		[BATTERY_CHARGING] = "charging",
		[BATTERY_FULL] = "full, on USB power",
		[BATTERY_NOT_CHARGING] = "on USB power, not charging",
	};
	struct battery_status b;

	battery_get(&b);
	if (b.gauge.state == BATTERY_UNKNOWN) {
		shell_print(sh, "battery: no reading");
		return;
	}
	shell_print(sh, "battery: %u%%, %.2f V, %s", b.gauge.percent, (double)b.gauge.mv / 1000.0,
		    states[b.gauge.state]);
	if (b.charger_error) {
		shell_print(sh, "charger error: 0x%02x", b.charger_error);
	}
}

static const char *destination(unsigned int routes)
{
	if (routes == MIDI_ROUTE_NONE) {
		return "nobody";
	}
	if (routes == MIDI_ROUTE_USB) {
		return "USB";
	}
	return routes & MIDI_ROUTE_USB ? "USB and Bluetooth" : "Bluetooth";
}

static void print_bluetooth(const struct shell *sh)
{
	static const char *const visibility[] = {
		[BLE_CLOSED] = "nobody else can connect",
		[BLE_PAIRED_ONLY] = "only paired devices can connect",
		[BLE_OPEN] = "any device can connect",
	};

	shell_print(sh, "Bluetooth: %s", visibility[ble_hosts_visibility()]);
	for (int slot = 0; slot < HOST_SLOTS; slot++) {
		struct host h;
		struct ble_midi_status b;

		if (!ble_hosts_get(slot, &h)) {
			continue;
		}

		const char *name = h.name[0] ? h.name : "(no name)";

		if (!h.connected) {
			shell_print(sh, "  %s: paired", name);
			continue;
		}
		ble_midi_get_status(h.link, &b);
		shell_print(sh, "  %s: connected, %s, %s, interval %u.%02u ms, %u sent, %u skipped", name,
			    h.paired ? "paired" : "not paired", b.subscribed ? "listening" : "not listening yet",
			    b.interval_us / 1000, (b.interval_us % 1000) / 10, b.sent, b.busy);
	}
}

static int cmd_status(const struct shell *sh, size_t argc, char **argv)
{
	struct app_status st;
	struct pedal_cfg c;

	app_get_status(&st);
	cfg_get(&c);

	if (st.calibrating) {
		shell_print(sh, "calibrating");
	} else if (st.ready) {
		shell_print(sh, "calibrated: %.1f degrees of travel", (double)st.range_deg);
		shell_print(sh, "foot: %.1f degrees from rest, swivel %.0f deg/s", (double)st.angle_deg,
			    (double)st.yaw_dps);
		shell_print(sh, "value: %d from the foot, %d sent%s", st.live, st.out,
			    st.frozen ? " (frozen)" : (st.picking_up ? " (waiting for pickup)" : ""));
	} else {
		shell_print(sh, "not calibrated: press the button or type 'pedal cal'");
	}
	shell_print(sh, "MIDI: CC %u on channel %u", c.cc, c.channel + 1);
	shell_print(sh, "response: dead zones %u%% and %u%%, curve %u.%02u, smoothing %u ms, fusion %u ms",
		    c.dead_lo_pct, c.dead_hi_pct, c.curve_x100 / 100, c.curve_x100 % 100, c.smooth_ms,
		    c.fusion_ms);
	shell_print(sh, "swivel freeze: %s at %u deg/s, lookback %u ms", c.swivel_freeze ? "on" : "off",
		    c.swivel_dps, c.lookback_ms);
	if (c.pickup) {
		shell_print(sh, "pickup: on, takes over within %u steps of the frozen value",
			    c.pickup_window);
	} else {
		shell_print(sh, "pickup: off, unfreezing jumps to the foot");
	}
	shell_print(sh, "values go to: %s (sending to both at once is %s)", destination(midi_out_routes(c.send_both)),
		    c.send_both ? "on" : "off");
	shell_print(sh, "USB MIDI: %s", usb_midi_connected() ? "connected" : "not connected");
	print_bluetooth(sh);
	print_battery(sh);
	shell_print(sh, "IMU: %u samples, %u interrupts", st.samples, st.irqs);
	return 0;
}

static int cmd_stream(const struct shell *sh, size_t argc, char **argv)
{
	bool on;

	if (!parse_on_off(sh, argv[1], &on)) {
		return -EINVAL;
	}
	app_set_stream(on);
	return 0;
}

static int cmd_cal(const struct shell *sh, size_t argc, char **argv)
{
	app_start_calibration();
	return 0;
}

static int cmd_freeze(const struct shell *sh, size_t argc, char **argv)
{
	app_toggle_freeze();
	return 0;
}

static int cmd_send(const struct shell *sh, size_t argc, char **argv)
{
	long v;

	if (!parse_long(sh, argv[1], 0, 127, &v)) {
		return -EINVAL;
	}

	int err = app_send_test((uint8_t)v);

	if (err == -ENOTCONN) {
		shell_error(sh, "no host is listening");
	} else if (err) {
		shell_error(sh, "send failed (%d)", err);
	}
	return err;
}

static bool parse_param(const struct shell *sh, const char *arg, enum pedal_param id, long *out)
{
	return parse_long(sh, arg, param_ranges[id].min, param_ranges[id].max, out);
}

/* Sets one parameter and saves. */
static int set_param(const struct shell *sh, const char *arg, enum pedal_param id)
{
	long v;

	if (!parse_param(sh, arg, id, &v)) {
		return -EINVAL;
	}
	param_set(cfg_lock(), id, v);
	cfg_unlock();
	return 0;
}

#define SET_PARAM(name, id)                                                                        \
	static int cmd_##name(const struct shell *sh, size_t argc, char **argv)                    \
	{                                                                                          \
		return set_param(sh, argv[1], id);                                                 \
	}

SET_PARAM(channel, PARAM_CHANNEL)
SET_PARAM(cc, PARAM_CC)
SET_PARAM(curve, PARAM_CURVE)
SET_PARAM(smooth, PARAM_SMOOTH)
SET_PARAM(fusion, PARAM_FUSION)
SET_PARAM(lookback, PARAM_LOOKBACK)

static int cmd_dead(const struct shell *sh, size_t argc, char **argv)
{
	long lo, hi;

	if (!parse_param(sh, argv[1], PARAM_DEAD_LO, &lo) ||
	    !parse_param(sh, argv[2], PARAM_DEAD_HI, &hi)) {
		return -EINVAL;
	}

	struct pedal_cfg *c = cfg_lock();

	param_set(c, PARAM_DEAD_LO, lo);
	param_set(c, PARAM_DEAD_HI, hi);
	cfg_unlock();
	return 0;
}

/* "on", "off", or a number, which also turns the feature on. */
static int set_switch_or_value(const struct shell *sh, const char *arg, enum pedal_param on_id,
			       enum pedal_param value_id)
{
	bool on = true;
	long v = -1;

	if (strcmp(arg, "on") == 0 || strcmp(arg, "off") == 0) {
		parse_on_off(sh, arg, &on);
	} else if (!parse_param(sh, arg, value_id, &v)) {
		return -EINVAL;
	}

	struct pedal_cfg *c = cfg_lock();

	param_set(c, on_id, on);
	if (v >= 0) {
		param_set(c, value_id, v);
	}
	cfg_unlock();
	return 0;
}

static int cmd_swivel(const struct shell *sh, size_t argc, char **argv)
{
	return set_switch_or_value(sh, argv[1], PARAM_SWIVEL, PARAM_SWIVEL_DPS);
}

static int cmd_pickup(const struct shell *sh, size_t argc, char **argv)
{
	return set_switch_or_value(sh, argv[1], PARAM_PICKUP, PARAM_PICKUP_WINDOW);
}

static int cmd_both(const struct shell *sh, size_t argc, char **argv)
{
	bool on;

	if (!parse_on_off(sh, argv[1], &on)) {
		return -EINVAL;
	}
	param_set(cfg_lock(), PARAM_SEND_BOTH, on);
	cfg_unlock();
	return 0;
}

static int cmd_defaults(const struct shell *sh, size_t argc, char **argv)
{
	params_reset(cfg_lock());
	cfg_unlock();
	shell_print(sh, "settings reset, calibration kept");
	return 0;
}

static int cmd_open(const struct shell *sh, size_t argc, char **argv)
{
	ble_hosts_open();
	return 0;
}

static int cmd_forget(const struct shell *sh, size_t argc, char **argv)
{
	ble_hosts_forget_all();
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(
	pedal_cmds,
	SHELL_CMD_ARG(status, NULL, "Show calibration, value, settings, connection and battery.", cmd_status,
		      1, 0),
	SHELL_CMD_ARG(stream, NULL, "on|off: print angle and value 20 times a second.", cmd_stream, 2,
		      0),
	SHELL_CMD_ARG(cal, NULL, "Calibrate: hold heel down still, then toes up still.", cmd_cal, 1,
		      0),
	SHELL_CMD_ARG(freeze, NULL, "Freeze or unfreeze, like the swivel gesture.", cmd_freeze, 1, 0),
	SHELL_CMD_ARG(send, NULL, "<0-127>: send a value, for MIDI mapping without moving.",
		      cmd_send, 2, 0),
	SHELL_CMD_ARG(ch, NULL, "<1-16>: MIDI channel.", cmd_channel, 2, 0),
	SHELL_CMD_ARG(cc, NULL, "<0-119>: controller number (11 expression, 1 mod wheel, 2 breath).",
		      cmd_cc, 2, 0),
	SHELL_CMD_ARG(curve, NULL, "<25-400>: response exponent x100; 100 linear, 200 finer at the bottom.",
		      cmd_curve, 2, 0),
	SHELL_CMD_ARG(smooth, NULL, "<0-200>: output smoothing in ms.", cmd_smooth, 2, 0),
	SHELL_CMD_ARG(fusion, NULL, "<50-2000>: gyro trust time in ms before gravity corrects it.",
		      cmd_fusion, 2, 0),
	SHELL_CMD_ARG(dead, NULL, "<lo> <hi>: percent of travel held at 0 and at 127 (0-30 each).", cmd_dead,
		      3, 0),
	SHELL_CMD_ARG(swivel, NULL, "on|off|<100-1000>: swivel freeze, or how fast the outward flick must be in deg/s.",
		      cmd_swivel, 2, 0),
	SHELL_CMD_ARG(lookback, NULL, "<0-300>: freeze the value from this many ms before the swivel.",
		      cmd_lookback, 2, 0),
	SHELL_CMD_ARG(pickup, NULL,
		      "on|off|<1-40>: after unfreezing, wait until the foot is within this many steps.",
		      cmd_pickup, 2, 0),
	SHELL_CMD_ARG(both, NULL, "on|off: send to USB and Bluetooth at once, for two different devices.",
		      cmd_both, 2, 0),
	SHELL_CMD_ARG(defaults, NULL, "Reset settings, keeping the calibration.", cmd_defaults, 1, 0),
	SHELL_CMD_ARG(open, NULL, "Let new Bluetooth devices find the pedal for two minutes.", cmd_open, 1, 0),
	SHELL_CMD_ARG(forget, NULL, "Forget all paired devices (same as holding the button 5 s).",
		      cmd_forget, 1, 0),
	SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(pedal, &pedal_cmds, "Toe pedal commands", NULL);
