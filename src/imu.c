/*
 * Minimal LSM6DS3TR-C driver over I2C. Zephyr's sensor driver isn't used: this keeps full control of the
 * registers and reads both sensors in one burst.
 *
 * The board powers the IMU from the PMIC's LDO1, which is on at boot, and wires its INT1 to the
 * devicetree's irq-gpios. INT1 pulses when a new accelerometer sample is ready.
 */
#include "imu.h"

#include <errno.h>

#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(imu, LOG_LEVEL_INF);

#define IMU_NODE DT_NODELABEL(lsm6ds3tr_c)

#define REG_DRDY_PULSE_CFG_G 0x0b
#define REG_INT1_CTRL 0x0d
#define REG_WHO_AM_I 0x0f
#define REG_CTRL1_XL 0x10
#define REG_CTRL2_G 0x11
#define REG_CTRL3_C 0x12
#define REG_OUTX_L_G 0x22

#define WHO_AM_I_VALUE 0x6a
#define CTRL3_SW_RESET 0x01
#define CTRL3_BDU_IF_INC 0x44     /* block data update, address auto-increment */
#define CTRL1_416HZ_4G 0x68       /* ODR 416 Hz, full scale +-4 g */
#define CTRL2_416HZ_1000DPS 0x68  /* ODR 416 Hz, full scale +-1000 dps */
#define DRDY_PULSED 0x80
#define INT1_DRDY_XL 0x01

#define ACCEL_G_PER_LSB 0.000122f                    /* +-4 g */
#define GYRO_RADS_PER_LSB (0.035f * TILT_DEG2RAD)    /* +-1000 dps */

static const struct i2c_dt_spec bus = I2C_DT_SPEC_GET(IMU_NODE);
static const struct gpio_dt_spec irq = GPIO_DT_SPEC_GET(IMU_NODE, irq_gpios);
static struct gpio_callback irq_cb;
static K_SEM_DEFINE(data_ready, 0, 1);
static atomic_t irq_count;

static void on_irq(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
	atomic_inc(&irq_count);
	k_sem_give(&data_ready);
}

static int write_reg(uint8_t reg, uint8_t value)
{
	return i2c_reg_write_byte_dt(&bus, reg, value);
}

int imu_init(void)
{
	uint8_t id = 0;
	int err = -ENODEV;

	if (!i2c_is_ready_dt(&bus)) {
		LOG_ERR("I2C bus not ready");
		return -ENODEV;
	}

	/* The IMU needs a few ms after its rail comes up. */
	for (int i = 0; i < 20; i++) {
		err = i2c_reg_read_byte_dt(&bus, REG_WHO_AM_I, &id);
		if (err == 0 && id == WHO_AM_I_VALUE) {
			break;
		}
		k_msleep(10);
	}
	if (err || id != WHO_AM_I_VALUE) {
		LOG_ERR("IMU not found (err %d, id 0x%02x)", err, id);
		return err ? err : -ENODEV;
	}

	err = write_reg(REG_CTRL3_C, CTRL3_SW_RESET);
	k_msleep(5);
	err = err ?: write_reg(REG_CTRL3_C, CTRL3_BDU_IF_INC);
	err = err ?: write_reg(REG_CTRL1_XL, CTRL1_416HZ_4G);
	err = err ?: write_reg(REG_CTRL2_G, CTRL2_416HZ_1000DPS);
	err = err ?: write_reg(REG_DRDY_PULSE_CFG_G, DRDY_PULSED);
	err = err ?: write_reg(REG_INT1_CTRL, INT1_DRDY_XL);
	if (err) {
		LOG_ERR("IMU setup failed (%d)", err);
		return err;
	}

	if (gpio_is_ready_dt(&irq) && gpio_pin_configure_dt(&irq, GPIO_INPUT) == 0 &&
	    gpio_pin_interrupt_configure_dt(&irq, GPIO_INT_EDGE_TO_ACTIVE) == 0) {
		gpio_init_callback(&irq_cb, on_irq, BIT(irq.pin));
		gpio_add_callback(irq.port, &irq_cb);
	} else {
		LOG_WRN("no data-ready interrupt, polling instead");
	}

	/* Let the gyro start up before the first reading is used. */
	k_msleep(80);
	LOG_INF("IMU ready at %d Hz", IMU_RATE_HZ);
	return 0;
}

int imu_read(struct vec3 *accel, struct vec3 *gyro, k_timeout_t timeout)
{
	uint8_t raw[12];

	(void)k_sem_take(&data_ready, timeout);

	int err = i2c_burst_read_dt(&bus, REG_OUTX_L_G, raw, sizeof(raw));

	if (err) {
		return err;
	}

	int16_t v[6];

	for (int i = 0; i < 6; i++) {
		v[i] = (int16_t)(raw[2 * i] | (raw[2 * i + 1] << 8));
	}
	*gyro = (struct vec3){v[0] * GYRO_RADS_PER_LSB, v[1] * GYRO_RADS_PER_LSB,
			      v[2] * GYRO_RADS_PER_LSB};
	*accel = (struct vec3){v[3] * ACCEL_G_PER_LSB, v[4] * ACCEL_G_PER_LSB,
			       v[5] * ACCEL_G_PER_LSB};
	return 0;
}

uint32_t imu_irq_count(void)
{
	return atomic_get(&irq_count);
}
