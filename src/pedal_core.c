#include "pedal_core.h"

#include <stdlib.h>
#include <string.h>

/* How far the smoothed value must move from the last sent value before a new one goes out. */
#define HYSTERESIS 0.75f
/* Still enough to capture a calibration position. */
#define STILL_RATE_RADS (20.0f * TILT_DEG2RAD)
#define STILL_ACCEL_G 0.1f

void pedal_cfg_defaults(struct pedal_cfg *cfg)
{
	*cfg = (struct pedal_cfg){
		.version = PEDAL_CFG_VERSION,
		.cal_valid = false,
		.channel = 0,
		.cc = 11, /* Expression */
		.fusion_ms = 300,
		.smooth_ms = 15,
		.dead_lo_pct = 4,
		.dead_hi_pct = 4,
		.curve_x100 = 100,
		.swivel_freeze = true,
		.swivel_dps = 250,
		.lookback_ms = 100,
		.pickup = true,
		.pickup_window = PEDAL_PICKUP_WINDOW_DEFAULT,
		.send_both = false,
	};
}

bool pedal_cfg_upgrade(struct pedal_cfg *cfg)
{
	if (cfg->version < 1 || cfg->version > PEDAL_CFG_VERSION) {
		return false;
	}
	if (cfg->version < 2) {
		cfg->pickup_window = PEDAL_PICKUP_WINDOW_DEFAULT;
	}
	if (cfg->version < 3) {
		cfg->send_both = false;
	}
	cfg->version = PEDAL_CFG_VERSION;
	return true;
}

static float clampf(float v, float lo, float hi)
{
	return v < lo ? lo : (v > hi ? hi : v);
}

static int sign_of(int v)
{
	return (v > 0) - (v < 0);
}

static bool before(uint32_t a, uint32_t b)
{
	return (int32_t)(a - b) < 0;
}

void pedal_core_init(struct pedal_core *c, const struct pedal_cfg *cfg)
{
	memset(c, 0, sizeof(*c));
	c->live = -1;
	c->out = -1;
	c->ready = cfg->cal_valid && tilt_set_cal(&c->tilt, &cfg->cal) == 0;
}

static void hist_push(struct pedal_core *c, uint32_t now_ms)
{
	if (c->hist_count > 0) {
		uint8_t newest = (c->hist_head + PEDAL_HIST_LEN - 1) % PEDAL_HIST_LEN;

		if (before(now_ms, c->hist_t[newest] + PEDAL_HIST_STEP_MS)) {
			return;
		}
	}
	c->hist_v[c->hist_head] = (uint8_t)c->live;
	c->hist_t[c->hist_head] = now_ms;
	c->hist_head = (c->hist_head + 1) % PEDAL_HIST_LEN;
	if (c->hist_count < PEDAL_HIST_LEN) {
		c->hist_count++;
	}
}

/* The newest recorded value at or before t, or the oldest one when the history doesn't reach back. */
static int hist_at(const struct pedal_core *c, uint32_t t)
{
	if (c->hist_count == 0) {
		return c->live < 0 ? 0 : c->live;
	}

	int found = -1;

	for (int i = 1; i <= c->hist_count; i++) {
		uint8_t idx = (c->hist_head + PEDAL_HIST_LEN - i) % PEDAL_HIST_LEN;

		found = c->hist_v[idx];
		if (!before(t, c->hist_t[idx])) {
			break;
		}
	}
	return found;
}

/* The foot is close enough to the held value, or has passed it, to take over. */
static bool pickup_reached(const struct pedal_core *c, const struct pedal_cfg *cfg)
{
	int gap = c->live - c->held;

	return abs(gap) <= cfg->pickup_window || sign_of(gap) != c->pickup_sign;
}

uint32_t pedal_core_toggle_freeze(struct pedal_core *c, const struct pedal_cfg *cfg, uint32_t since_ms)
{
	if (!c->frozen && !c->picking_up) {
		c->held = hist_at(c, since_ms - cfg->lookback_ms);
		c->frozen = true;
		return PEDAL_EV_FROZEN;
	}

	/* Unfreezing, or giving up a pickup in progress. */
	uint32_t events = c->frozen ? PEDAL_EV_UNFROZEN : PEDAL_EV_PICKED_UP;

	c->frozen = false;
	c->picking_up = false;
	if (events == PEDAL_EV_UNFROZEN && cfg->pickup) {
		c->pickup_sign = sign_of(c->live - c->held);
		c->picking_up = !pickup_reached(c, cfg);
	}
	return events;
}

/* Once a swivel is fast, the output goes back to, and holds, the value a freeze would take. */
static void swivel_hold_if_fast(struct pedal_core *c, const struct pedal_cfg *cfg)
{
	if (c->swivel_fast && !c->swivel_holding) {
		c->swivel_holding = true;
		c->swivel_hold_value = hist_at(c, c->swivel_start_ms - cfg->lookback_ms);
	}
}

/* See PEDAL_SWIVEL_* in pedal_core.h. */
static bool swivel_detect(struct pedal_core *c, const struct pedal_cfg *cfg, float yaw, float dt,
			  uint32_t now_ms)
{
	float fast = cfg->swivel_dps * TILT_DEG2RAD;
	float arm = PEDAL_SWIVEL_ARM * fast;

	if (before(now_ms, c->swivel_quiet_until_ms)) {
		return false;
	}

	if (c->swivel_sign != 0) {
		float outward_rate = c->swivel_sign * yaw;

		c->swivel_angle += yaw * dt;

		float outward = c->swivel_sign * c->swivel_angle;

		if (outward > c->swivel_peak) {
			c->swivel_peak = outward;
		}
		if (outward_rate > fast) {
			c->swivel_fast = true;
		}
		swivel_hold_if_fast(c, cfg);
		if (c->swivel_fast && c->swivel_peak >= PEDAL_SWIVEL_MIN_DEG * TILT_DEG2RAD &&
		    outward <= PEDAL_SWIVEL_RETURN * c->swivel_peak) {
			c->swivel_sign = 0;
			c->swivel_holding = false; /* the freeze or unfreeze takes over */
			c->swivel_quiet_until_ms = now_ms + PEDAL_SWIVEL_COOLDOWN_MS;
			return true;
		}

		bool expired = !before(now_ms, c->swivel_start_ms + PEDAL_SWIVEL_WINDOW_MS);
		bool fizzled = !c->swivel_fast && outward_rate < arm; /* slowed down before getting fast */

		if (!expired && !fizzled) {
			return false;
		}
		c->swivel_sign = 0;
		c->swivel_holding = false; /* not a swivel after all: follow the foot again */
	}

	if (fabsf(yaw) > arm) {
		c->swivel_sign = yaw > 0 ? 1 : -1;
		c->swivel_fast = fabsf(yaw) > fast;
		c->swivel_angle = yaw * dt;
		c->swivel_peak = fabsf(yaw) * dt;
		c->swivel_start_ms = now_ms;
		swivel_hold_if_fast(c, cfg);
	}
	return false;
}

int pedal_core_step(struct pedal_core *c, const struct pedal_cfg *cfg, struct vec3 accel,
		    struct vec3 gyro, float dt, uint32_t now_ms, uint32_t *events)
{
	*events = 0;
	if (!c->ready) {
		return -1;
	}

	c->pos = tilt_update(&c->tilt, cfg->fusion_ms / 1000.0f, accel, gyro, dt);
	if (!c->tilt.init) {
		return -1;
	}

	float lo = cfg->dead_lo_pct / 100.0f;
	float span = 1.0f - lo - cfg->dead_hi_pct / 100.0f;
	float x = clampf((c->pos - lo) / (span < 0.05f ? 0.05f : span), 0.0f, 1.0f);

	if (cfg->curve_x100 != 100) {
		x = powf(x, cfg->curve_x100 / 100.0f);
	}

	float tau = cfg->smooth_ms / 1000.0f;

	if (!c->smooth_init || tau <= 0.0f) {
		c->smooth = x;
		c->smooth_init = true;
	} else {
		c->smooth += (x - c->smooth) * dt / (tau + dt);
	}

	float v = c->smooth * 127.0f;

	if (c->live < 0 || fabsf(v - (float)c->live) >= HYSTERESIS) {
		c->live = (int)lroundf(v);
	}
	hist_push(c, now_ms);

	float yaw = tilt_yaw_rate(accel, gyro);

	c->yaw_dps = yaw * TILT_RAD2DEG;
	if (!cfg->swivel_freeze) {
		c->swivel_sign = 0;
		c->swivel_holding = false;
	} else if (swivel_detect(c, cfg, yaw, dt, now_ms)) {
		*events |= pedal_core_toggle_freeze(c, cfg, c->swivel_start_ms);
	}

	if (c->picking_up && pickup_reached(c, cfg)) {
		c->picking_up = false;
		*events |= PEDAL_EV_PICKED_UP;
	}

	int want;

	if (c->frozen || c->picking_up) {
		want = c->held;
	} else if (c->swivel_holding) {
		want = c->swivel_hold_value;
	} else {
		want = c->live;
	}

	if (want == c->out) {
		return -1;
	}
	c->out = want;
	return want;
}

void cal_start(struct cal_capture *c, uint32_t now_ms)
{
	memset(c, 0, sizeof(*c));
	c->phase = CAL_REST;
	c->start_ms = now_ms;
	c->last_ms = now_ms;
}

enum cal_phase cal_step(struct cal_capture *c, struct vec3 accel, struct vec3 gyro, uint32_t now_ms,
			struct tilt_cal *out)
{
	if (c->phase == CAL_DONE || c->phase == CAL_FAILED) {
		return c->phase;
	}
	if (!before(now_ms, c->start_ms + CAL_TIMEOUT_MS)) {
		c->phase = CAL_FAILED;
		return c->phase;
	}

	uint32_t elapsed = now_ms - c->last_ms;
	bool still = vec3_norm(gyro) < STILL_RATE_RADS &&
		     fabsf(vec3_norm(accel) - 1.0f) < STILL_ACCEL_G;

	c->last_ms = now_ms;
	if (still && c->phase == CAL_UP &&
	    tilt_angle_between(accel, c->rest) < CAL_MIN_UP_DEG * TILT_DEG2RAD) {
		still = false; /* still, but not raised yet */
	}
	if (!still) {
		c->sum = (struct vec3){0};
		c->still_ms = 0;
		return c->phase;
	}

	c->sum = vec3_add(c->sum, accel);
	c->still_ms += elapsed;
	if (c->still_ms < CAL_STILL_MS) {
		return c->phase;
	}

	if (c->phase == CAL_REST) {
		c->rest = c->sum;
		c->sum = (struct vec3){0};
		c->still_ms = 0;
		c->phase = CAL_UP;
		return c->phase;
	}

	struct tilt_state check;

	out->rest = c->rest;
	out->up = c->sum;
	c->phase = tilt_set_cal(&check, out) == 0 ? CAL_DONE : CAL_FAILED;
	return c->phase;
}
