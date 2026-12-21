/* Host tests for the battery percentage and the low-battery LED. */
#include "battery_gauge.h"
#include "check.h"

static void test_curve(void)
{
	CHECK(battery_percent(4250) == 100 && battery_percent(4200) == 100, "full");
	CHECK(battery_percent(3840) == 50, "half");
	CHECK(battery_percent(3730) == 20 && battery_percent(3690) == 10, "low and critical");
	CHECK(battery_percent(3270) == 0 && battery_percent(2500) == 0 && battery_percent(0) == 0, "empty");
	CHECK(battery_percent(4000) == 78, "between points, got %d", battery_percent(4000));
	for (int mv = 3001; mv <= 4300; mv++) {
		CHECK(battery_percent(mv) >= battery_percent(mv - 1), "falls at %d mV", mv);
	}
}

static void feed(struct battery_gauge *g, enum battery_state state, int mv, int times)
{
	while (times-- > 0) {
		battery_gauge_update(g, state, mv);
	}
}

static void test_gauge(void)
{
	struct battery_gauge g = {0};

	feed(&g, BATTERY_DISCHARGING, 3840, 1);
	CHECK(g.percent == 50, "the first reading counts right away, got %d", g.percent);

	/* A steady battery with 10 mV of noise doesn't flicker. */
	feed(&g, BATTERY_DISCHARGING, 3840, 50);
	int lo = g.percent, hi = g.percent;

	for (int i = 0; i < 500; i++) {
		feed(&g, BATTERY_DISCHARGING, 3840 + (i * 7) % 21 - 10, 1);
		lo = g.percent < lo ? g.percent : lo;
		hi = g.percent > hi ? g.percent : hi;
	}
	CHECK(hi == 50 && lo >= 47, "noise moved it %d-%d", lo, hi);

	feed(&g, BATTERY_DISCHARGING, 3730, 200);
	CHECK(g.percent == 20, "follows the voltage down, got %d", g.percent);
	feed(&g, BATTERY_DISCHARGING, 3950, 200);
	CHECK(g.percent >= 67, "a real rise is believed, got %d", g.percent);

	feed(&g, BATTERY_CHARGING, 4200, 200);
	CHECK(g.percent == 99, "not 100 until charging ends, got %d", g.percent);
	feed(&g, BATTERY_FULL, 4180, 1);
	CHECK(g.percent == 100, "full");
	feed(&g, BATTERY_DISCHARGING, 4150, 1);
	CHECK(g.percent == 95, "unplugging starts from the voltage, got %d", g.percent);

	feed(&g, BATTERY_UNKNOWN, 0, 1);
	feed(&g, BATTERY_DISCHARGING, 3840, 1);
	CHECK(g.percent == 50, "recovers after a failed reading, got %d", g.percent);
}

/* Lit time and number of blinks over 10 s. */
static void led(enum battery_state state, int percent, int *lit_ms, int *blinks)
{
	struct battery_gauge g = {.state = state, .percent = percent};
	bool was = battery_led_on(&g, 4999);

	*lit_ms = *blinks = 0;
	for (uint32_t t = 5000; t < 15000; t++) {
		bool on = battery_led_on(&g, t);

		*lit_ms += on;
		*blinks += on && !was;
		was = on;
	}
}

static void test_led(void)
{
	int lit, blinks;

	led(BATTERY_DISCHARGING, 20, &lit, &blinks);
	CHECK(lit == 0, "off at 20%%");
	led(BATTERY_DISCHARGING, 19, &lit, &blinks);
	CHECK(blinks == 2 && lit == 1000, "19%%: %d blinks, %d ms", blinks, lit);
	led(BATTERY_DISCHARGING, 10, &lit, &blinks);
	CHECK(blinks == 2 && lit == 1000, "10%%: %d blinks, %d ms", blinks, lit);
	led(BATTERY_DISCHARGING, 9, &lit, &blinks);
	CHECK(blinks == 4 && lit == 400, "9%%: %d blinks, %d ms", blinks, lit);
	led(BATTERY_NOT_CHARGING, 9, &lit, &blinks);
	CHECK(blinks == 4, "plugged in but not charging still warns");
	led(BATTERY_CHARGING, 5, &lit, &blinks);
	CHECK(lit == 0, "off while charging");
	led(BATTERY_UNKNOWN, 0, &lit, &blinks);
	CHECK(lit == 0, "off without a reading");
}

int main(void)
{
	test_curve();
	test_gauge();
	test_led();
	return report();
}
