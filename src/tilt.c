#include "tilt.h"

/* Accelerometer readings further than this from 1 g are not trusted as a gravity reference. */
#define ACCEL_TRUST_G 0.25f

static bool unit(struct vec3 v, struct vec3 *out)
{
	float n = vec3_norm(v);

	if (!(n > 1e-6f)) {
		return false;
	}
	*out = vec3_scale(v, 1.0f / n);
	return true;
}

float tilt_angle_between(struct vec3 a, struct vec3 b)
{
	return atan2f(vec3_norm(vec3_cross(a, b)), vec3_dot(a, b));
}

int tilt_set_cal(struct tilt_state *s, const struct tilt_cal *cal)
{
	struct vec3 r, u, axis;

	if (!unit(cal->rest, &r) || !unit(cal->up, &u) || !unit(vec3_cross(r, u), &axis)) {
		return -1;
	}

	float range = tilt_angle_between(r, u);

	if (range < TILT_MIN_RANGE_DEG * TILT_DEG2RAD) {
		return -1;
	}

	s->rest = r;
	s->axis = axis;
	s->range = range;
	s->angle = 0.0f;
	s->init = false;
	return 0;
}

/* Angle of the accelerometer reading around the pedal axis, measured from rest. */
static bool accel_angle(const struct tilt_state *s, struct vec3 accel, float *angle)
{
	struct vec3 in_plane = vec3_sub(accel, vec3_scale(s->axis, vec3_dot(accel, s->axis)));

	/* Gravity nearly along the pedal axis: the foot is on its side and the angle is meaningless. */
	if (vec3_norm(in_plane) < 0.5f * vec3_norm(accel)) {
		return false;
	}
	*angle = atan2f(vec3_dot(vec3_cross(s->rest, in_plane), s->axis), vec3_dot(s->rest, in_plane));
	return true;
}

float tilt_update(struct tilt_state *s, float tau_s, struct vec3 accel, struct vec3 gyro, float dt)
{
	float measured;
	bool have_measured = accel_angle(s, accel, &measured) &&
			     fabsf(vec3_norm(accel) - 1.0f) < ACCEL_TRUST_G;

	if (!s->init) {
		if (have_measured) {
			s->angle = measured;
			s->init = true;
		}
		return s->angle / s->range;
	}

	/*
	 * A world-fixed vector seen from a sensor turning at rate w changes as -w x v, so gravity turns
	 * around the pedal axis at minus the gyro rate about that axis.
	 */
	float predicted = s->angle - vec3_dot(gyro, s->axis) * dt;

	if (have_measured) {
		float alpha = tau_s / (tau_s + dt);

		s->angle = alpha * predicted + (1.0f - alpha) * measured;
	} else {
		s->angle = predicted;
	}
	return s->angle / s->range;
}

float tilt_yaw_rate(struct vec3 accel, struct vec3 gyro)
{
	struct vec3 g;

	if (!unit(accel, &g)) {
		return 0.0f;
	}
	return vec3_dot(gyro, g);
}
