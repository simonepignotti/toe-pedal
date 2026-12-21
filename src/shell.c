/* 'pedal' shell commands on the serial console. Every setting change is saved right away. */
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <zephyr/shell/shell.h>

#include "app.h"
#include "ble_midi.h"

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

static int cmd_status(const struct shell *sh, size_t argc, char **argv)
{
	struct app_status st;
	struct pedal_cfg c;
	struct ble_midi_status b;

	app_get_status(&st);
	cfg_get(&c);
	ble_midi_get_status(&b);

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
	if (b.connected) {
		shell_print(sh, "Bluetooth: connected, %s, interval %u.%02u ms, %s, %u sent, %u skipped",
			    b.subscribed ? "listening" : "not listening yet", b.interval_us / 1000,
			    (b.interval_us % 1000) / 10, b.encrypted ? "paired" : "not paired", b.sent,
			    b.busy);
	} else {
		shell_print(sh, "Bluetooth: advertising, not connected");
	}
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

/* Sets one numeric field and saves. */
#define SET_FIELD(field, lo, hi, adjust)                                                           \
	static int cmd_##field(const struct shell *sh, size_t argc, char **argv)                   \
	{                                                                                          \
		long v;                                                                            \
		if (!parse_long(sh, argv[1], lo, hi, &v)) {                                        \
			return -EINVAL;                                                            \
		}                                                                                  \
		struct pedal_cfg *c = cfg_lock();                                                  \
		c->field = v + (adjust);                                                           \
		cfg_unlock();                                                                      \
		return 0;                                                                          \
	}

SET_FIELD(channel, 1, 16, -1)
SET_FIELD(cc, 0, 119, 0)
SET_FIELD(curve_x100, 25, 400, 0)
SET_FIELD(smooth_ms, 0, 200, 0)
SET_FIELD(fusion_ms, 50, 2000, 0)
SET_FIELD(lookback_ms, 0, 300, 0)

static int cmd_dead(const struct shell *sh, size_t argc, char **argv)
{
	long lo, hi;

	if (!parse_long(sh, argv[1], 0, 30, &lo) || !parse_long(sh, argv[2], 0, 30, &hi)) {
		return -EINVAL;
	}

	struct pedal_cfg *c = cfg_lock();

	c->dead_lo_pct = lo;
	c->dead_hi_pct = hi;
	cfg_unlock();
	return 0;
}

static int cmd_swivel(const struct shell *sh, size_t argc, char **argv)
{
	bool on = true;
	long dps = 0;

	if (strcmp(argv[1], "on") != 0 && strcmp(argv[1], "off") != 0) {
		if (!parse_long(sh, argv[1], 100, 1000, &dps)) {
			return -EINVAL;
		}
	} else {
		parse_on_off(sh, argv[1], &on);
	}

	struct pedal_cfg *c = cfg_lock();

	c->swivel_freeze = on;
	if (dps) {
		c->swivel_dps = dps;
	}
	cfg_unlock();
	return 0;
}

static int cmd_pickup(const struct shell *sh, size_t argc, char **argv)
{
	bool on = true;
	long window = 0;

	if (strcmp(argv[1], "on") != 0 && strcmp(argv[1], "off") != 0) {
		if (!parse_long(sh, argv[1], 1, 40, &window)) {
			return -EINVAL;
		}
	} else {
		parse_on_off(sh, argv[1], &on);
	}

	struct pedal_cfg *c = cfg_lock();

	c->pickup = on;
	if (window) {
		c->pickup_window = window;
	}
	cfg_unlock();
	return 0;
}

static int cmd_defaults(const struct shell *sh, size_t argc, char **argv)
{
	struct pedal_cfg *c = cfg_lock();
	struct pedal_cfg fresh;

	pedal_cfg_defaults(&fresh);
	fresh.cal = c->cal;
	fresh.cal_valid = c->cal_valid;
	*c = fresh;
	cfg_unlock();
	shell_print(sh, "settings reset, calibration kept");
	return 0;
}

static int cmd_forget(const struct shell *sh, size_t argc, char **argv)
{
	ble_midi_forget_hosts();
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(
	pedal_cmds,
	SHELL_CMD_ARG(status, NULL, "Show calibration, value, settings and connection.", cmd_status,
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
		      cmd_curve_x100, 2, 0),
	SHELL_CMD_ARG(smooth, NULL, "<0-200>: output smoothing in ms.", cmd_smooth_ms, 2, 0),
	SHELL_CMD_ARG(fusion, NULL, "<50-2000>: gyro trust time in ms before gravity corrects it.",
		      cmd_fusion_ms, 2, 0),
	SHELL_CMD_ARG(dead, NULL, "<lo> <hi>: % of travel held at 0 and at 127 (0-30 each).", cmd_dead,
		      3, 0),
	SHELL_CMD_ARG(swivel, NULL, "on|off|<100-1000>: swivel freeze, or how fast the outward flick must be in deg/s.",
		      cmd_swivel, 2, 0),
	SHELL_CMD_ARG(lookback, NULL, "<0-300>: freeze the value from this many ms before the swivel.",
		      cmd_lookback_ms, 2, 0),
	SHELL_CMD_ARG(pickup, NULL,
		      "on|off|<1-40>: after unfreezing, wait until the foot is within this many steps.",
		      cmd_pickup, 2, 0),
	SHELL_CMD_ARG(defaults, NULL, "Reset settings, keeping the calibration.", cmd_defaults, 1, 0),
	SHELL_CMD_ARG(forget, NULL, "Forget paired hosts (same as holding the button 5 s).",
		      cmd_forget, 1, 0),
	SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(pedal, &pedal_cmds, "Toe pedal commands", NULL);
