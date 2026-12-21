/*
 * Toe-tilt expression pedal: reads the IMU at 416 Hz, turns the foot angle into a MIDI CC and sends it
 * over BLE-MIDI. The on-board button starts calibration; holding it for 5 s forgets paired hosts.
 *
 * LEDs: red blinking = calibration, heel down; green blinking = calibration, toes up;
 * short red blink every second = not calibrated; red on = frozen; red slow blink = waiting for pickup;
 * short blue blink every 2 s = no host listening. On top of those: long yellow blink every 5 s = battery
 * below 20%, two quick yellow blinks every 5 s = below 10%.
 */
#include <errno.h>
#include <string.h>

#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/spinlock.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/printk.h>

#include "app.h"
#include "battery.h"
#include "ble_midi.h"
#include "imu.h"
#include "remote.h"

LOG_MODULE_REGISTER(pedal, LOG_LEVEL_INF);

#define BUTTON_SHORT_MIN_MS 50
#define BUTTON_SHORT_MAX_MS 2000
#define BUTTON_FORGET_MS 5000
#define STREAM_PERIOD_MS 50
#define LINK_POLL_MS 100
#define RESULT_FLASH_MS 1000

static const struct gpio_dt_spec led_red = GPIO_DT_SPEC_GET(DT_NODELABEL(red_led), gpios);
static const struct gpio_dt_spec led_green = GPIO_DT_SPEC_GET(DT_NODELABEL(green_led), gpios);
static const struct gpio_dt_spec led_blue = GPIO_DT_SPEC_GET(DT_NODELABEL(blue_led), gpios);
static const struct gpio_dt_spec button = GPIO_DT_SPEC_GET(DT_ALIAS(sw0), gpios);

static struct pedal_cfg cur;
static struct pedal_core core;
static struct cal_capture cap;
static bool calibrating;
static enum cal_result last_cal;
static bool host_listening;

static atomic_t cal_request;
static atomic_t freeze_request;
static atomic_t stream_on;

static struct app_status status;
static struct k_spinlock status_lock;

/* LED result flash after calibration or forgetting hosts. */
static uint32_t flash_until;
static bool flash_r, flash_g, flash_b;

static void flash(uint32_t now, bool r, bool g, bool b)
{
	flash_until = now + RESULT_FLASH_MS;
	flash_r = r;
	flash_g = g;
	flash_b = b;
}

static bool is_before(uint32_t a, uint32_t b)
{
	return (int32_t)(a - b) < 0;
}

static void leds_init(void)
{
	gpio_pin_configure_dt(&led_red, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&led_green, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&led_blue, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&button, GPIO_INPUT);
}

static void leds_update(uint32_t now)
{
	static int last = -1;
	bool r = false, g = false, b = false;

	if (calibrating) {
		bool on = (now / 125) % 2;

		r = cap.phase == CAL_REST && on;
		g = cap.phase == CAL_UP && on;
	} else if (is_before(now, flash_until)) {
		r = flash_r;
		g = flash_g;
		b = flash_b;
	} else {
		if (!core.ready) {
			r = now % 1000 < 60;
		} else if (core.frozen) {
			r = true;
		} else if (core.picking_up) {
			r = (now / 250) % 2;
		}
		b = !host_listening && now % 2000 < 40;

		struct battery_status battery;

		battery_get(&battery);
		if (battery_led_on(&battery.gauge, now)) {
			r = g = true; /* yellow */
			b = false;
		}
	}

	int state = r | g << 1 | b << 2;

	if (state != last) {
		gpio_pin_set_dt(&led_red, r);
		gpio_pin_set_dt(&led_green, g);
		gpio_pin_set_dt(&led_blue, b);
		last = state;
	}
}

static void button_poll(uint32_t now)
{
	static bool was_pressed;
	static bool forgot;
	static uint32_t pressed_at;
	bool pressed = gpio_pin_get_dt(&button) > 0;

	if (pressed && !was_pressed) {
		pressed_at = now;
		forgot = false;
	} else if (pressed && !forgot && now - pressed_at >= BUTTON_FORGET_MS) {
		forgot = true;
		ble_midi_forget_hosts();
		printk("Forgot all paired hosts. Connect again from Audio MIDI Setup.\n");
		flash(now, false, false, true);
	} else if (!pressed && was_pressed && !forgot) {
		uint32_t held = now - pressed_at;

		if (held >= BUTTON_SHORT_MIN_MS && held < BUTTON_SHORT_MAX_MS) {
			atomic_set(&cal_request, 1);
		}
	}
	was_pressed = pressed;
}

static void calibration_step(struct vec3 accel, struct vec3 gyro, uint32_t now)
{
	enum cal_phase before = cap.phase;
	struct tilt_cal result;
	enum cal_phase phase = cal_step(&cap, accel, gyro, now, &result);

	if (phase == CAL_UP && before == CAL_REST) {
		printk("Rest captured. Now raise your toes all the way, heel down, and hold still.\n");
	} else if (phase == CAL_DONE) {
		struct pedal_cfg *c = cfg_lock();

		c->cal = result;
		c->cal_valid = true;
		cfg_unlock();
		calibrating = false;
		last_cal = CAL_RESULT_OK;
		printk("Calibrated: %.1f degrees of travel.\n",
		       (double)(tilt_angle_between(result.rest, result.up) * TILT_RAD2DEG));
		flash(now, false, true, false);
	} else if (phase == CAL_FAILED) {
		calibrating = false;
		last_cal = CAL_RESULT_FAILED;
		printk("Calibration failed: no still toes-up position at least %d degrees above rest "
		       "within %d s. The previous calibration is kept.\n",
		       (int)CAL_MIN_UP_DEG, CAL_TIMEOUT_MS / 1000);
		flash(now, true, false, false);
	}
}

/* Fastest swivel rate since the last stream line, signed, so short flicks between lines still show. */
static float yaw_peak_dps;

static void stream_print(void)
{
	char bar[33];
	int filled = core.out < 0 ? 0 : (core.out * 32 + 63) / 127;

	memset(bar, '#', filled);
	memset(bar + filled, ' ', 32 - filled);
	bar[32] = '\0';
	printk("%6.1f deg %5.0f dps %4d %c|%s|\n", (double)(core.tilt.angle * TILT_RAD2DEG),
	       (double)yaw_peak_dps, core.out,
	       core.frozen ? 'F' : (core.picking_up ? 'P' : ' '), bar);
	yaw_peak_dps = 0.0f;
}

static void print_events(uint32_t events)
{
	if (events & PEDAL_EV_FROZEN) {
		printk("Frozen at %d.\n", core.held);
	}
	if (events & PEDAL_EV_UNFROZEN) {
		printk(core.picking_up ? "Unfrozen: move to %d to take over.\n" : "Unfrozen.\n",
		       core.held);
	}
	if (events & PEDAL_EV_PICKED_UP) {
		printk("Picked up.\n");
	}
}

static void apply_config_changes(void)
{
	struct pedal_cfg next;

	if (!cfg_take_changed()) {
		return;
	}
	cfg_get(&next);

	bool cal_changed = next.cal_valid != cur.cal_valid ||
			   memcmp(&next.cal, &cur.cal, sizeof(next.cal)) != 0;

	cur = next;
	if (cal_changed) {
		pedal_core_init(&core, &cur);
	}
}

static void update_status(uint32_t samples)
{
	k_spinlock_key_t key = k_spin_lock(&status_lock);

	status = (struct app_status){
		.ready = core.ready,
		.calibrating = calibrating,
		.cal_up = calibrating && cap.phase == CAL_UP,
		.cal_result = last_cal,
		.frozen = core.frozen,
		.picking_up = core.picking_up,
		.angle_deg = core.tilt.angle * TILT_RAD2DEG,
		.range_deg = core.ready ? core.tilt.range * TILT_RAD2DEG : 0.0f,
		.yaw_dps = core.yaw_dps,
		.live = core.live,
		.out = core.out,
		.samples = samples,
		.irqs = imu_irq_count(),
	};
	k_spin_unlock(&status_lock, key);
}

void app_get_status(struct app_status *out)
{
	k_spinlock_key_t key = k_spin_lock(&status_lock);

	*out = status;
	k_spin_unlock(&status_lock, key);
}

void app_start_calibration(void)
{
	atomic_set(&cal_request, 1);
}

void app_toggle_freeze(void)
{
	atomic_set(&freeze_request, 1);
}

void app_set_stream(bool on)
{
	atomic_set(&stream_on, on);
}

int app_send_test(uint8_t value)
{
	struct pedal_cfg c;

	cfg_get(&c);
	return ble_midi_send_cc(c.channel, c.cc, value);
}

int main(void)
{
	leds_init();
	if (ble_midi_init(&remote_handlers)) {
		return 0;
	}
	battery_start();
	cfg_get(&cur);
	(void)cfg_take_changed();
	pedal_core_init(&core, &cur);

	printk("\nToe pedal: CC %u on channel %u. %s\n", cur.cc, cur.channel + 1,
	       core.ready ? "Calibrated." : "Not calibrated: press the button or type 'pedal cal'.");
	printk("Type 'pedal' for commands.\n");

	if (imu_init()) {
		/* Without the IMU there is nothing to do: fast red blink. */
		for (;;) {
			gpio_pin_toggle_dt(&led_red);
			k_msleep(100);
		}
	}

	int pending = -1;
	uint32_t samples = 0;
	uint32_t last_cycles = k_cycle_get_32();
	uint32_t next_stream = 0, next_link_poll = 0;

	for (;;) {
		struct vec3 accel, gyro;

		if (imu_read(&accel, &gyro, K_MSEC(5))) {
			k_msleep(10);
			continue;
		}

		uint32_t cycles = k_cycle_get_32();
		float dt = k_cyc_to_us_floor32(cycles - last_cycles) / 1e6f;
		uint32_t now = k_uptime_get_32();

		last_cycles = cycles;
		dt = dt < 0.0005f ? 0.0005f : (dt > 0.05f ? 0.05f : dt);
		samples++;

		apply_config_changes();

		if (atomic_cas(&cal_request, 1, 0)) {
			calibrating = true;
			cal_start(&cap, now);
			printk("Calibrating: heel down, foot relaxed at its rest position, hold still.\n");
		}

		if (calibrating) {
			calibration_step(accel, gyro, now);
			atomic_set(&freeze_request, 0); /* not kept for when calibration ends */
			apply_config_changes(); /* so the status never pairs "done" with the old travel */
		} else {
			uint32_t events = 0;

			if (atomic_cas(&freeze_request, 1, 0) && core.ready) {
				events |= pedal_core_toggle_freeze(&core, &cur, now);
			}

			uint32_t step_events;
			int value = pedal_core_step(&core, &cur, accel, gyro, dt, now, &step_events);

			events |= step_events;
			if (fabsf(core.yaw_dps) > fabsf(yaw_peak_dps)) {
				yaw_peak_dps = core.yaw_dps;
			}
			if (value >= 0) {
				pending = value;
			}
			print_events(events);
		}

		if (!is_before(now, next_link_poll)) {
			struct ble_midi_status link;

			ble_midi_get_status(&link);
			if (link.subscribed && !host_listening && core.out >= 0) {
				pending = core.out; /* a new host gets the current value right away */
			}
			host_listening = link.subscribed;
			next_link_poll = now + LINK_POLL_MS;
		}

		if (pending >= 0 && ble_midi_send_cc(cur.channel, cur.cc, (uint8_t)pending) != -EBUSY) {
			pending = -1;
		}

		update_status(samples);
		remote_poll(&cur, now, pending < 0);
		leds_update(now);
		button_poll(now);

		if (atomic_get(&stream_on) && !calibrating && !is_before(now, next_stream)) {
			stream_print();
			next_stream = now + STREAM_PERIOD_MS;
		}
	}
	return 0;
}
