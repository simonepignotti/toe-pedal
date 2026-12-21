#include "battery.h"

#include <zephyr/bluetooth/services/bas.h>
#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/sensor/npm13xx_charger.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/spinlock.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(battery, LOG_LEVEL_INF);

/*
 * BCHGCHARGESTATUS bits. Bit 0, "battery detected", is documented as not available, so with USB power and
 * no battery the charger just reports what it sees on the empty terminals, usually "completed".
 */
#define CHG_COMPLETED BIT(1)
#define CHG_TRICKLE BIT(2)
#define CHG_CONSTANT_CURRENT BIT(3)
#define CHG_CONSTANT_VOLTAGE BIT(4)
/* VBUSINSTATUS: USB power present */
#define VBUS_PRESENT BIT(0)

static const struct device *const charger = DEVICE_DT_GET(DT_NODELABEL(pmic_charger));

static struct battery_status latest;
static struct k_spinlock lock;

static int read_channel(enum sensor_channel chan, struct sensor_value *out)
{
	int err = sensor_channel_get(charger, chan, out);

	if (err) {
		LOG_WRN("charger channel %d unreadable (%d)", chan, err);
	}
	return err;
}

static enum battery_state read_state(int *mv, uint8_t *error)
{
	struct sensor_value volts, status, vbus, err_reason;
	int err = sensor_sample_fetch(charger);

	if (err) {
		LOG_WRN("reading the power chip failed (%d)", err);
		return BATTERY_UNKNOWN;
	}
	if (read_channel(SENSOR_CHAN_GAUGE_VOLTAGE, &volts) ||
	    read_channel((enum sensor_channel)SENSOR_CHAN_NPM13XX_CHARGER_STATUS, &status) ||
	    read_channel((enum sensor_channel)SENSOR_CHAN_NPM13XX_CHARGER_ERROR, &err_reason) ||
	    read_channel((enum sensor_channel)SENSOR_CHAN_NPM13XX_CHARGER_VBUS_STATUS, &vbus)) {
		return BATTERY_UNKNOWN;
	}
	*mv = sensor_value_to_milli(&volts);
	*error = err_reason.val1;

	if (!(vbus.val1 & VBUS_PRESENT)) {
		return BATTERY_DISCHARGING;
	}
	if (status.val1 & CHG_COMPLETED) {
		return BATTERY_FULL;
	}
	if (status.val1 & (CHG_TRICKLE | CHG_CONSTANT_CURRENT | CHG_CONSTANT_VOLTAGE)) {
		return BATTERY_CHARGING;
	}
	return BATTERY_NOT_CHARGING;
}

static void battery_thread(void *a, void *b, void *c)
{
	struct battery_status next = {0};
	int reported = -1;

	if (!device_is_ready(charger)) {
		LOG_ERR("power chip not ready, no battery level");
		return;
	}

	for (;;) {
		int mv = 0;
		enum battery_state state;

		next.charger_error = 0;
		state = read_state(&mv, &next.charger_error);
		battery_gauge_update(&next.gauge, state, mv);

		k_spinlock_key_t key = k_spin_lock(&lock);

		latest = next;
		k_spin_unlock(&lock, key);

		if (state != BATTERY_UNKNOWN && next.gauge.percent != reported) {
			int err = bt_bas_set_battery_level(next.gauge.percent);

			if (err) {
				LOG_WRN("Bluetooth battery level not sent (%d)", err);
			}
			reported = next.gauge.percent;
		}
		k_msleep(BATTERY_PERIOD_MS);
	}
}

/*
 * The power chip's I2C bus is bit-banged, so a reading keeps the CPU busy for milliseconds. At the lowest
 * priority it never delays the motion samples.
 */
K_THREAD_DEFINE(battery_tid, 1536, battery_thread, NULL, NULL, NULL, K_LOWEST_APPLICATION_THREAD_PRIO, 0,
		K_TICKS_FOREVER);

void battery_start(void)
{
	k_thread_start(battery_tid);
}

void battery_get(struct battery_status *out)
{
	k_spinlock_key_t key = k_spin_lock(&lock);

	*out = latest;
	k_spin_unlock(&lock, key);
}
