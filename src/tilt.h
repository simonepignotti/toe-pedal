/*
 * Foot angle from accelerometer and gyroscope readings, independent of how the board is mounted.
 *
 * Calibration takes two gravity readings in the sensor frame: foot at rest (heel down) and toes fully up.
 * The rotation between them defines the pedal axis and its range. The angle around that axis comes from a
 * complementary filter: the gyroscope gives the fast response and the accelerometer corrects drift.
 *
 * Plain C with no Zephyr dependencies, so the host tests can build it.
 */
#ifndef TILT_H
#define TILT_H

#include <math.h>
#include <stdbool.h>

#define TILT_DEG2RAD 0.017453292f
#define TILT_RAD2DEG 57.29578f

struct vec3 {
	float x, y, z;
};

/* Gravity direction in the sensor frame (any length) at the two ends of the pedal travel. */
struct tilt_cal {
	struct vec3 rest;
	struct vec3 up;
};

struct tilt_state {
	struct vec3 rest; /* unit vector */
	struct vec3 axis; /* unit vector: rotating rest about it by +range gives up */
	float range;      /* radians */
	float angle;      /* fused angle from rest, radians */
	bool init;
};

/* Smallest calibrated travel that is accepted. */
#define TILT_MIN_RANGE_DEG 10.0f

static inline float vec3_dot(struct vec3 a, struct vec3 b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

static inline struct vec3 vec3_cross(struct vec3 a, struct vec3 b)
{
	return (struct vec3){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

static inline struct vec3 vec3_scale(struct vec3 a, float k)
{
	return (struct vec3){a.x * k, a.y * k, a.z * k};
}

static inline struct vec3 vec3_add(struct vec3 a, struct vec3 b)
{
	return (struct vec3){a.x + b.x, a.y + b.y, a.z + b.z};
}

static inline struct vec3 vec3_sub(struct vec3 a, struct vec3 b)
{
	return (struct vec3){a.x - b.x, a.y - b.y, a.z - b.z};
}

static inline float vec3_norm(struct vec3 a)
{
	return sqrtf(vec3_dot(a, a));
}

/* Returns 0, or -1 when the readings are unusable or less than TILT_MIN_RANGE_DEG apart. */
int tilt_set_cal(struct tilt_state *s, const struct tilt_cal *cal);

/* Angle in radians between two gravity readings. */
float tilt_angle_between(struct vec3 a, struct vec3 b);

/*
 * Feeds one sample: accel in g, gyro in rad/s, dt in seconds, tau_s the filter time constant.
 * Returns the position along the calibrated travel: 0 at rest, 1 at toes up, outside that range beyond them.
 */
float tilt_update(struct tilt_state *s, float tau_s, struct vec3 accel, struct vec3 gyro, float dt);

/* Rotation rate about the vertical (gravity) axis in rad/s: a foot swivel. */
float tilt_yaw_rate(struct vec3 accel, struct vec3 gyro);

#endif
