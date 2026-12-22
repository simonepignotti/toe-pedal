/*
 * Turns IMU samples into a 0-127 controller value: response shaping, smoothing, the swivel gesture that
 * freezes the value, pickup after unfreezing, and the calibration capture.
 *
 * Plain C with no Zephyr dependencies, so the host tests can build it.
 */
#ifndef PEDAL_CORE_H
#define PEDAL_CORE_H

#include <stdbool.h>
#include <stdint.h>

#include "tilt.h"

/*
 * Bump when struct pedal_cfg changes, and teach pedal_cfg_upgrade to convert the previous versions so
 * stored calibrations survive. Version 2 added pickup_window, version 3 send_both.
 */
#define PEDAL_CFG_VERSION 3
#define PEDAL_PICKUP_WINDOW_DEFAULT 10

struct pedal_cfg {
	uint16_t version;
	bool cal_valid;
	struct tilt_cal cal;
	uint8_t channel;      /* 0-15, shown to the user as 1-16 */
	uint8_t cc;           /* 0-119 */
	uint16_t fusion_ms;   /* how long the gyro is trusted before the accelerometer corrects it */
	uint16_t smooth_ms;   /* output smoothing; 0 turns it off */
	uint8_t dead_lo_pct;  /* the first part of the travel that still sends 0 */
	uint8_t dead_hi_pct;  /* the last part of the travel that already sends 127 */
	uint16_t curve_x100;  /* response exponent x100: 100 linear, above 100 finer control at the bottom */
	bool swivel_freeze;   /* swivel gesture toggles freeze */
	uint16_t swivel_dps;  /* speed the outward flick of a swivel must exceed */
	uint16_t lookback_ms; /* the frozen value is the one this long before the gesture started */
	bool pickup;          /* after unfreezing, hold until the foot reaches the frozen value */
	uint8_t pickup_window; /* "reaches" means within this many steps, so up to this big a jump */
	bool send_both;        /* values go to USB and Bluetooth at once, instead of USB first */
};

void pedal_cfg_defaults(struct pedal_cfg *cfg);
/*
 * Makes a stored record of an earlier version current. New fields sit in what used to be padding, so their
 * stored bytes mean nothing and are set here. Returns false for a version this firmware doesn't know.
 */
bool pedal_cfg_upgrade(struct pedal_cfg *cfg);

enum {
	PEDAL_EV_FROZEN = 1 << 0,
	PEDAL_EV_UNFROZEN = 1 << 1,
	PEDAL_EV_PICKED_UP = 1 << 2,
};

#define PEDAL_HIST_LEN 64
#define PEDAL_HIST_STEP_MS 5 /* history covers PEDAL_HIST_LEN * PEDAL_HIST_STEP_MS = 320 ms */
/*
 * A swivel: the toes turn sideways about the vertical, with the outward flick faster than swivel_dps and
 * at least PEDAL_SWIVEL_MIN_DEG, then come back to within PEDAL_SWIVEL_RETURN of the furthest point at any
 * speed. The whole gesture must fit in PEDAL_SWIVEL_WINDOW_MS. Tracking starts once the turn is a
 * quarter of swivel_dps, so the angle includes the start of the flick.
 */
#define PEDAL_SWIVEL_WINDOW_MS 800
#define PEDAL_SWIVEL_COOLDOWN_MS 600
#define PEDAL_SWIVEL_MIN_DEG 8.0f
#define PEDAL_SWIVEL_RETURN 0.35f
#define PEDAL_SWIVEL_ARM 0.25f

struct pedal_core {
	struct tilt_state tilt;
	bool ready; /* calibrated */
	float pos;  /* last unshaped position: 0 rest, 1 toes up */
	float smooth;
	bool smooth_init;
	int live;  /* value from the current foot position, -1 before the first sample */
	int out;   /* value last returned, -1 before the first one */
	int held;  /* value while frozen or picking up */
	bool frozen;
	bool picking_up;
	int pickup_sign;
	float yaw_dps;

	int swivel_sign;    /* direction of the outward turn of a swivel in progress, 0 when none */
	bool swivel_fast;   /* the outward turn has passed swivel_dps */
	float swivel_angle; /* signed yaw since the swivel started, radians */
	float swivel_peak;  /* furthest point in the outward direction, radians */
	/*
	 * While a fast swivel is in progress the output holds the value from before it started: the toes
	 * often lift a little as they swivel, and that shouldn't reach the output if the swivel freezes.
	 */
	bool swivel_holding;
	int swivel_hold_value;
	uint32_t swivel_start_ms;
	uint32_t swivel_quiet_until_ms;

	uint8_t hist_v[PEDAL_HIST_LEN];
	uint32_t hist_t[PEDAL_HIST_LEN];
	uint8_t hist_head;
	uint8_t hist_count;
};

/* Resets the state and applies the calibration in cfg. */
void pedal_core_init(struct pedal_core *c, const struct pedal_cfg *cfg);

/*
 * Feeds one sample: accel in g, gyro in rad/s, dt in seconds. Returns the new value to send when it
 * changed, otherwise -1. Sets PEDAL_EV_* bits in *events.
 */
int pedal_core_step(struct pedal_core *c, const struct pedal_cfg *cfg, struct vec3 accel,
		    struct vec3 gyro, float dt, uint32_t now_ms, uint32_t *events);

/* Freezes at the value from lookback_ms before since_ms, or unfreezes. Returns PEDAL_EV_* bits. */
uint32_t pedal_core_toggle_freeze(struct pedal_core *c, const struct pedal_cfg *cfg,
				  uint32_t since_ms);

/* Calibration: hold the foot still at rest, then still with the toes fully up. */
enum cal_phase {
	CAL_REST,
	CAL_UP,
	CAL_DONE,
	CAL_FAILED,
};

#define CAL_STILL_MS 800
#define CAL_TIMEOUT_MS 30000
#define CAL_MIN_UP_DEG 12.0f

struct cal_capture {
	enum cal_phase phase;
	struct vec3 sum;
	uint32_t still_ms;
	uint32_t start_ms;
	uint32_t last_ms;
	struct vec3 rest;
};

void cal_start(struct cal_capture *c, uint32_t now_ms);

/* Fills *out and returns CAL_DONE once both positions are captured. */
enum cal_phase cal_step(struct cal_capture *c, struct vec3 accel, struct vec3 gyro, uint32_t now_ms,
			struct tilt_cal *out);

#endif
