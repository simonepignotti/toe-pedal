/* On-board LSM6DS3TR-C: accelerometer and gyroscope at 416 Hz. */
#ifndef IMU_H
#define IMU_H

#include <zephyr/kernel.h>

#include "tilt.h"

#define IMU_RATE_HZ 416

int imu_init(void);

/* Waits for the next sample, or until the timeout, and reads it: accel in g, gyro in rad/s. */
int imu_read(struct vec3 *accel, struct vec3 *gyro, k_timeout_t timeout);

/* Interrupts seen, for diagnosing a missing data-ready line (reads still work by polling). */
uint32_t imu_irq_count(void);

#endif
