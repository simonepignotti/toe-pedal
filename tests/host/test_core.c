/*
 * Host tests for the tilt and pedal logic against a simulated foot.
 *
 * The board is mounted on the shoe at an arbitrary orientation. The foot pitches about a horizontal world
 * axis (toe tilt) and can swivel about the vertical. The simulator produces what the IMU would read:
 * specific force R^T * up in g, and body rate R^T * w_world in rad/s, where R maps sensor to world.
 *
 * Build and run: tests/host/run.sh
 */
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "pedal_core.h"

struct mat3 {
	float m[3][3];
};

static struct mat3 rot(struct vec3 axis, float angle)
{
	float n = vec3_norm(axis);
	float x = axis.x / n, y = axis.y / n, z = axis.z / n;
	float c = cosf(angle), s = sinf(angle), t = 1 - c;

	return (struct mat3){{{t * x * x + c, t * x * y - s * z, t * x * z + s * y},
			      {t * x * y + s * z, t * y * y + c, t * y * z - s * x},
			      {t * x * z - s * y, t * y * z + s * x, t * z * z + c}}};
}

static struct mat3 mul(struct mat3 a, struct mat3 b)
{
	struct mat3 r = {0};

	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++) {
			for (int k = 0; k < 3; k++) {
				r.m[i][j] += a.m[i][k] * b.m[k][j];
			}
		}
	}
	return r;
}

static struct vec3 mul_t(struct mat3 a, struct vec3 v) /* a^T v */
{
	return (struct vec3){a.m[0][0] * v.x + a.m[1][0] * v.y + a.m[2][0] * v.z,
			     a.m[0][1] * v.x + a.m[1][1] * v.y + a.m[2][1] * v.z,
			     a.m[0][2] * v.x + a.m[1][2] * v.y + a.m[2][2] * v.z};
}

static float frand(void)
{
	return (float)((double)rand() / RAND_MAX * 2 - 1);
}

/* Simulated foot. Angles in degrees, rates in deg/s. */
struct foot {
	struct mat3 mount;   /* sensor to shoe */
	float pitch, pitch_rate;
	float yaw, yaw_rate;
	float noise_g, noise_dps;
	struct vec3 extra_accel; /* linear acceleration added for this sample, in g */
};

static const struct vec3 WORLD_UP = {0, 0, 1};
static const struct vec3 PITCH_AXIS = {0, 1, 0}; /* the heel's hinge, horizontal */

static void foot_read(const struct foot *f, struct vec3 *accel, struct vec3 *gyro)
{
	struct mat3 r = mul(rot(WORLD_UP, f->yaw * TILT_DEG2RAD),
			    mul(rot(PITCH_AXIS, f->pitch * TILT_DEG2RAD), f->mount));
	/* World angular velocity: yaw about up, pitch about the yawed pitch axis. */
	struct vec3 pitch_axis_w = {-sinf(f->yaw * TILT_DEG2RAD), cosf(f->yaw * TILT_DEG2RAD), 0};
	struct vec3 w_world = vec3_add(vec3_scale(WORLD_UP, f->yaw_rate * TILT_DEG2RAD),
				       vec3_scale(pitch_axis_w, f->pitch_rate * TILT_DEG2RAD));

	*accel = mul_t(r, vec3_add(WORLD_UP, f->extra_accel));
	*gyro = mul_t(r, w_world);
	*accel = vec3_add(*accel, (struct vec3){f->noise_g * frand(), f->noise_g * frand(),
						 f->noise_g * frand()});
	*gyro = vec3_add(*gyro, vec3_scale((struct vec3){frand(), frand(), frand()},
					   f->noise_dps * TILT_DEG2RAD));
}

#define RATE_HZ 416
#define DT (1.0f / RATE_HZ)

struct sim {
	struct foot foot;
	struct pedal_cfg cfg;
	struct pedal_core core;
	uint32_t now_ms_x1000; /* microseconds, to keep exact 416 Hz timing */
	int out;
	uint32_t events;
	int sends;
	int out_min, out_max; /* range of values sent since sim_track() */
};

static void sim_track(struct sim *s)
{
	s->out_min = s->out_max = s->out;
}

static uint32_t sim_now(const struct sim *s)
{
	return s->now_ms_x1000 / 1000;
}

/* Moves pitch linearly to target over ms, then holds. Runs the core on every sample. */
static void sim_run(struct sim *s, float pitch_to, float yaw_to, int ms)
{
	int steps = ms * RATE_HZ / 1000;
	float pitch_from = s->foot.pitch, yaw_from = s->foot.yaw;

	for (int i = 1; i <= steps; i++) {
		float k = (float)i / steps;
		float prev_pitch = s->foot.pitch, prev_yaw = s->foot.yaw;

		s->foot.pitch = pitch_from + (pitch_to - pitch_from) * k;
		s->foot.yaw = yaw_from + (yaw_to - yaw_from) * k;
		s->foot.pitch_rate = (s->foot.pitch - prev_pitch) / DT;
		s->foot.yaw_rate = (s->foot.yaw - prev_yaw) / DT;

		struct vec3 a, g;
		uint32_t ev;

		foot_read(&s->foot, &a, &g);
		s->now_ms_x1000 += 1000000 / RATE_HZ;

		int v = pedal_core_step(&s->core, &s->cfg, a, g, DT, sim_now(s), &ev);

		if (v >= 0) {
			s->out = v;
			s->sends++;
			s->out_min = v < s->out_min ? v : s->out_min;
			s->out_max = v > s->out_max ? v : s->out_max;
		}
		s->events |= ev;
	}
	s->foot.pitch_rate = 0;
	s->foot.yaw_rate = 0;
}

static void sim_init(struct sim *s, struct mat3 mount, float range_deg)
{
	memset(s, 0, sizeof(*s));
	s->foot.mount = mount;
	s->foot.noise_g = 0.01f;
	s->foot.noise_dps = 0.5f;
	s->out = -1;
	pedal_cfg_defaults(&s->cfg);

	/* Calibrate through the capture state machine, like the device does. */
	struct cal_capture cap;
	struct vec3 a, g;
	enum cal_phase phase;

	cal_start(&cap, 0);
	for (uint32_t t = 0;; t += 2) {
		if (t == 1500) {
			s->foot.pitch = range_deg; /* toes up after 1.5 s */
		}
		foot_read(&s->foot, &a, &g);
		phase = cal_step(&cap, a, g, t, &s->cfg.cal);
		if (phase == CAL_DONE || phase == CAL_FAILED || t > 10000) {
			break;
		}
	}
	CHECK(phase == CAL_DONE, "calibration finished in phase %d", phase);
	s->cfg.cal_valid = phase == CAL_DONE;
	s->foot.pitch = 0;
	pedal_core_init(&s->core, &s->cfg);
	CHECK(s->core.ready, "core ready after calibration");
	CHECK(fabsf(s->core.tilt.range * TILT_RAD2DEG - range_deg) < 1.0f, "range %.1f, expected %.1f",
	      s->core.tilt.range * TILT_RAD2DEG, range_deg);
}

static struct mat3 odd_mount(void)
{
	return mul(rot((struct vec3){1, 0.3f, -0.2f}, 1.1f), rot((struct vec3){0, 0, 1}, 2.3f));
}

static void test_sweep(struct mat3 mount, const char *name)
{
	struct sim s;

	sim_init(&s, mount, 30);
	sim_run(&s, 0, 0, 500);
	CHECK(s.out == 0, "[%s] rest sends 0, got %d", name, s.out);

	sim_run(&s, 30, 0, 600);
	sim_run(&s, 30, 0, 300);
	CHECK(s.out == 127, "[%s] toes up sends 127, got %d", name, s.out);

	/* Halfway in angle is halfway in value (linear curve, symmetric dead zones). */
	sim_run(&s, 15, 0, 400);
	sim_run(&s, 15, 0, 400);
	CHECK(abs(s.out - 64) <= 2, "[%s] halfway sends about 64, got %d", name, s.out);

	/* Beyond the calibrated travel clamps. */
	sim_run(&s, -10, 0, 400);
	sim_run(&s, -10, 0, 300);
	CHECK(s.out == 0, "[%s] below rest clamps to 0, got %d", name, s.out);
	sim_run(&s, 40, 0, 400);
	sim_run(&s, 40, 0, 300);
	CHECK(s.out == 127, "[%s] beyond toes up clamps to 127, got %d", name, s.out);
}

/* The gyro must carry fast moves: during the move the output already tracks the angle closely. */
static void test_fast_move_tracks(void)
{
	struct sim s;

	sim_init(&s, odd_mount(), 30);
	sim_run(&s, 0, 0, 300);
	/* 0 to 30 degrees in 100 ms, then check right away. */
	sim_run(&s, 30, 0, 100);
	CHECK(s.out >= 110, "after a fast move the value is already near the top, got %d", s.out);

	/* Linear acceleration during the move must not throw the angle off. */
	s.foot.extra_accel = (struct vec3){0.2f, 0, 0.15f};
	sim_run(&s, 0, 0, 100);
	s.foot.extra_accel = (struct vec3){0};
	CHECK(s.out <= 15, "after a fast move down with shaking the value is near 0, got %d", s.out);
}

/* A wrong gyro sign would make the fused angle run away from the accelerometer during motion. */
static void test_gyro_sign(void)
{
	struct sim s;

	sim_init(&s, odd_mount(), 30);
	sim_run(&s, 0, 0, 300);
	s.cfg.fusion_ms = 60000; /* trust the gyro almost entirely */
	sim_run(&s, 20, 0, 300);
	float deg = s.core.tilt.angle * TILT_RAD2DEG;

	CHECK(fabsf(deg - 20) < 2, "gyro-only angle follows the foot: %.1f deg, expected 20", deg);
}

static void test_still_output_is_quiet(void)
{
	struct sim s;

	sim_init(&s, odd_mount(), 25);
	sim_run(&s, 12, 0, 500);
	sim_run(&s, 12, 0, 300); /* let the smoothing settle */
	/* About 3x the LSM6DS3TR-C's noise at this rate (uniform 0.01 g is about 6 mg rms per axis). */
	s.foot.noise_g = 0.01f;
	s.foot.noise_dps = 1;
	int before = s.sends;

	sim_run(&s, 12, 0, 3000);
	CHECK(s.sends - before <= 2, "a still foot with sensor noise sent %d messages in 3 s",
	      s.sends - before);
}

/* A swivel turns the foot about the vertical: it must not change the pitch value. */
static void test_swivel_freeze_and_pickup(void)
{
	struct sim s;

	sim_init(&s, odd_mount(), 30);
	sim_run(&s, 20, 0, 400);
	sim_run(&s, 20, 0, 300);
	int before = s.out;

	CHECK(abs(before - 85) <= 3, "20 of 30 degrees sends about 85, got %d", before);

	/* Toes swivel 25 degrees out and back in 160 ms: about 300 deg/s each way. */
	s.events = 0;
	sim_run(&s, 20, 25, 80);
	CHECK(s.out == before, "the swivel itself doesn't move the value: %d -> %d", before, s.out);
	sim_run(&s, 20, 0, 80);
	CHECK(s.events & PEDAL_EV_FROZEN, "swivel out and back freezes");
	CHECK(s.core.frozen, "frozen");

	/* Frozen: the foot can go anywhere. */
	sim_run(&s, 0, 0, 400);
	sim_run(&s, 30, 0, 400);
	sim_run(&s, 5, 0, 400);
	CHECK(s.out == before, "frozen value stays at %d, got %d", before, s.out);

	/* Unfreeze at 5 degrees: pickup holds until the foot comes back up to the frozen value. */
	s.events = 0;
	sim_run(&s, 5, 25, 80);
	sim_run(&s, 5, 0, 80);
	CHECK(s.events & PEDAL_EV_UNFROZEN, "second swivel unfreezes");
	CHECK(s.core.picking_up, "waiting for pickup");
	sim_run(&s, 15, 0, 300);
	CHECK(s.out == before, "below the frozen value the output still holds %d, got %d", before,
	      s.out);
	s.events = 0;
	sim_run(&s, 25, 0, 400);
	CHECK(s.events & PEDAL_EV_PICKED_UP, "crossing the frozen value picks up");
	sim_run(&s, 25, 0, 300);
	CHECK(s.out > before + 10, "after pickup the value follows the foot: %d", s.out);
}

/*
 * The two swivels from the user's trace that the first detector missed, with the threshold at 130 deg/s:
 * a fast flick out and a slow return.
 */
static void test_swivel_slow_return(void)
{
	struct sim s;

	sim_init(&s, odd_mount(), 30);
	s.cfg.swivel_dps = 130;
	sim_run(&s, 10, 0, 300);

	/* 15 degrees out at about 190 deg/s, back at about 70 deg/s. */
	s.events = 0;
	sim_run(&s, 10, 15, 80);
	sim_run(&s, 10, 0, 215);
	CHECK(s.events & PEDAL_EV_FROZEN, "fast out, 70 deg/s back freezes");
	sim_run(&s, 10, 0, 700); /* past the cooldown */

	/* 10 degrees out at about 140 deg/s, back at about 25 deg/s. */
	s.events = 0;
	sim_run(&s, 10, 10, 70);
	sim_run(&s, 10, 0, 400);
	CHECK(s.events & PEDAL_EV_UNFROZEN, "fast out, 25 deg/s back unfreezes");
}

/*
 * From the user's trace: the toes lift about 3.5 degrees while swivelling. That lift must not reach the
 * output: the value stays at what it was before the swivel, then freezes there.
 */
static void test_swivel_no_jump(void)
{
	struct sim s;

	sim_init(&s, odd_mount(), 30);
	s.cfg.swivel_dps = 130;
	sim_run(&s, 2.6f, 0, 400);
	sim_run(&s, 2.6f, 0, 300);
	int before = s.out;

	sim_track(&s);
	s.events = 0;
	sim_run(&s, 3.1f, 1.5f, 20); /* starting to turn: 75 deg/s, below the threshold */
	sim_run(&s, 6.1f, 13.5f, 50); /* the flick out: 240 deg/s, toes lifting */
	sim_run(&s, 3.0f, 0, 200);    /* back at 60 deg/s */
	CHECK(s.events & PEDAL_EV_FROZEN, "swivel with toe lift freezes");
	CHECK(s.out == before, "frozen at the value before the swivel, %d, got %d", before, s.out);
	CHECK(s.out_max - before <= 2, "during the swivel the value rose at most 2, went %d -> %d",
	      before, s.out_max);
}

/* A fast turn that never comes back holds the value only until the gesture window ends. */
static void test_failed_swivel_releases(void)
{
	struct sim s;

	sim_init(&s, odd_mount(), 30);
	s.cfg.swivel_dps = 130;
	sim_run(&s, 10, 0, 400);
	sim_run(&s, 10, 0, 300);
	sim_run(&s, 14, 30, 100); /* fast turn one way with the toes going up */
	CHECK(s.core.swivel_holding, "held while it could still be a swivel");
	sim_run(&s, 14, 30, 800);
	CHECK(!s.core.swivel_holding && !s.core.frozen, "released once the window passed");
	CHECK(s.out == s.core.live, "following the foot again: sent %d, foot %d", s.out, s.core.live);
	/* (14/30 - 0.04) / 0.92 * 127 = 59 */
	CHECK(abs(s.out - 59) <= 2, "14 of 30 degrees sends about 59, got %d", s.out);
}

/* Pickup takes over within pickup_window steps, so a frozen value near the top is reachable. */
static void test_pickup_window(void)
{
	struct sim s;

	sim_init(&s, odd_mount(), 30);
	sim_run(&s, 28.5f, 0, 400);
	sim_run(&s, 28.5f, 0, 300);
	int frozen_at = s.out;

	CHECK(frozen_at >= 124, "near the top sends at least 124, got %d", frozen_at);
	pedal_core_toggle_freeze(&s.core, &s.cfg, sim_now(&s));
	sim_run(&s, 10, 0, 400);
	pedal_core_toggle_freeze(&s.core, &s.cfg, sim_now(&s));
	CHECK(s.core.picking_up, "waiting for pickup after unfreezing far from the value");

	sim_run(&s, 24, 0, 300); /* about 105: still more than 10 away */
	CHECK(s.core.picking_up && s.out == frozen_at, "21 steps away still holds %d, got %d",
	      frozen_at, s.out);
	sim_run(&s, 27, 0, 300); /* about 119: within 10 */
	CHECK(!s.core.picking_up, "within 10 steps picks up without reaching %d", frozen_at);
	CHECK(abs(s.out - 119) <= 2, "then follows the foot, about 119, got %d", s.out);

	/* Unfreezing close to the frozen value needs no pickup at all. */
	pedal_core_toggle_freeze(&s.core, &s.cfg, sim_now(&s));
	sim_run(&s, 26, 0, 300);
	pedal_core_toggle_freeze(&s.core, &s.cfg, sim_now(&s));
	CHECK(!s.core.picking_up, "unfreezing within 10 steps follows the foot right away");
}

/* Turning the body, one-way turns, slow swivels and small twitches must not freeze. */
static void test_no_false_swivel(void)
{
	struct sim s;

	sim_init(&s, odd_mount(), 30);
	s.cfg.swivel_dps = 130;
	sim_run(&s, 10, 0, 300);
	s.events = 0;

	sim_run(&s, 10, 90, 1000); /* turning around at 90 deg/s */
	sim_run(&s, 10, 90, 700);

	sim_run(&s, 10, 120, 100); /* a fast turn one way, then turning back later */
	sim_run(&s, 10, 120, 600);
	sim_run(&s, 10, 100, 400);
	sim_run(&s, 10, 100, 700);

	sim_run(&s, 10, 120, 300); /* a slow swivel, 20 degrees out and back at 67 deg/s */
	sim_run(&s, 10, 100, 300);
	sim_run(&s, 10, 100, 700);

	sim_run(&s, 10, 105, 25); /* a fast twitch: 5 degrees at 200 deg/s, out and back */
	sim_run(&s, 10, 100, 25);

	CHECK(!(s.events & PEDAL_EV_FROZEN), "no freeze without a real swivel");
}

static void test_calibration_rejects_small_range(void)
{
	struct cal_capture cap;
	struct tilt_cal cal;
	struct foot f = {.mount = odd_mount()};
	struct vec3 a, g;
	enum cal_phase phase = CAL_REST;

	cal_start(&cap, 0);
	for (uint32_t t = 0; t < 10000 && phase != CAL_DONE && phase != CAL_FAILED; t += 2) {
		f.pitch = t < 1500 ? 0 : 8; /* only 8 degrees: below the 12 degree minimum */
		foot_read(&f, &a, &g);
		phase = cal_step(&cap, a, g, t, &cal);
	}
	CHECK(phase == CAL_UP, "an 8 degree raise doesn't complete calibration, phase %d", phase);

	cal_start(&cap, 0);
	for (uint32_t t = 0; t < 40000 && phase != CAL_DONE && phase != CAL_FAILED; t += 2) {
		f.pitch = 0;
		foot_read(&f, &a, &g);
		phase = cal_step(&cap, a, g, t, &cal);
	}
	CHECK(phase == CAL_FAILED, "calibration times out without a raise, phase %d", phase);
}

static void test_curve(void)
{
	struct sim s;

	sim_init(&s, odd_mount(), 30);
	s.cfg.curve_x100 = 200;
	sim_run(&s, 15, 0, 400);
	sim_run(&s, 15, 0, 400);
	CHECK(abs(s.out - 32) <= 3, "curve 2.0 at halfway sends about 32, got %d", s.out);
}

/* Stored settings from earlier firmware: the calibration stays, and leftover padding doesn't become settings. */
static void test_upgrade(void)
{
	for (int version = 1; version <= PEDAL_CFG_VERSION; version++) {
		struct pedal_cfg cfg;

		pedal_cfg_defaults(&cfg);
		cfg.version = version;
		cfg.cal_valid = true;
		cfg.cal.rest.x = 0.5f;
		cfg.swivel_dps = 130;
		cfg.pickup_window = 25;
		memset(&cfg.send_both, version < 3 ? 0xff : 1, 1);
		CHECK(pedal_cfg_upgrade(&cfg) && cfg.version == PEDAL_CFG_VERSION, "version %d", version);
		CHECK(cfg.cal_valid && cfg.cal.rest.x == 0.5f && cfg.swivel_dps == 130, "%d keeps settings", version);
		CHECK(cfg.pickup_window == (version < 2 ? PEDAL_PICKUP_WINDOW_DEFAULT : 25), "%d pickup", version);
		CHECK(cfg.send_both == (version >= 3), "%d send_both", version);
	}

	struct pedal_cfg cfg = {.version = PEDAL_CFG_VERSION + 1};

	CHECK(!pedal_cfg_upgrade(&cfg), "newer version refused");
	cfg.version = 0;
	CHECK(!pedal_cfg_upgrade(&cfg), "version 0 refused");
}

int main(void)
{
	srand(1);
	test_upgrade();
	test_sweep(rot((struct vec3){0, 0, 1}, 0), "flat mount");
	test_sweep(odd_mount(), "odd mount");
	test_sweep(rot((struct vec3){1, 0, 0}, 1.5708f), "sideways mount");
	test_fast_move_tracks();
	test_gyro_sign();
	test_still_output_is_quiet();
	test_swivel_freeze_and_pickup();
	test_swivel_slow_return();
	test_swivel_no_jump();
	test_failed_swivel_releases();
	test_pickup_window();
	test_no_false_swivel();
	test_calibration_rejects_small_range();
	test_curve();

	return report();
}
