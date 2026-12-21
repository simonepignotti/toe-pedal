/*
 * Battery percentage from its voltage, and the low-battery LED pattern. Plain C with no Zephyr
 * dependencies, so the host tests can build it.
 */
#ifndef BATTERY_GAUGE_H
#define BATTERY_GAUGE_H

#include <stdbool.h>
#include <stdint.h>

/* The numbers are part of the SysEx protocol. */
enum battery_state {
	BATTERY_UNKNOWN,      /* no reading */
	BATTERY_DISCHARGING,  /* running on the battery */
	BATTERY_CHARGING,
	BATTERY_FULL,         /* on USB power, charging finished */
	BATTERY_NOT_CHARGING, /* on USB power, but the charger is stopped */
};

#define BATTERY_LOW_PCT 20
#define BATTERY_CRITICAL_PCT 10

struct battery_gauge {
	enum battery_state state;
	float mv; /* smoothed */
	uint8_t percent;
};

/* Charge left for a resting single-cell LiPo at this voltage, 0-100. */
uint8_t battery_percent(float mv);

/* Feeds one reading, taken every BATTERY_PERIOD_MS. */
#define BATTERY_PERIOD_MS 2000
void battery_gauge_update(struct battery_gauge *g, enum battery_state state, int mv);

/*
 * Whether the yellow low-battery LED is lit now: below 20% one half-second blink every 5 s, below 10%
 * two quick blinks every 5 s, and nothing while charging or full.
 */
bool battery_led_on(const struct battery_gauge *g, uint32_t now_ms);

#endif
