#include "battery_gauge.h"

#include <math.h>
#include <stddef.h>

#define SMOOTHING 0.1f /* per reading, so about 20 s */
#define REBOUND_PCT 3  /* how far the percentage must go the "wrong" way before it is believed */
#define LED_PERIOD_MS 5000

/* A typical LiPo discharge curve at light load, highest first. */
static const struct {
	uint16_t mv;
	uint8_t percent;
} curve[] = {
	{4200, 100}, {4150, 95}, {4110, 90}, {4080, 85}, {4020, 80}, {3980, 75}, {3950, 70},
	{3910, 65},  {3870, 60}, {3850, 55}, {3840, 50}, {3820, 45}, {3800, 40}, {3790, 35},
	{3770, 30},  {3750, 25}, {3730, 20}, {3710, 15}, {3690, 10}, {3610, 5},  {3270, 0},
};

uint8_t battery_percent(float mv)
{
	const size_t n = sizeof(curve) / sizeof(curve[0]);

	if (mv >= curve[0].mv) {
		return curve[0].percent;
	}
	for (size_t i = 1; i < n; i++) {
		if (mv >= curve[i].mv) {
			float part = (mv - curve[i].mv) / (curve[i - 1].mv - curve[i].mv);

			return lroundf(curve[i].percent + part * (curve[i - 1].percent - curve[i].percent));
		}
	}
	return 0;
}

void battery_gauge_update(struct battery_gauge *g, enum battery_state state, int mv)
{
	bool restart = state != g->state || state == BATTERY_UNKNOWN;

	g->state = state;
	if (state == BATTERY_UNKNOWN) {
		g->mv = 0.0f;
		g->percent = 0;
		return;
	}
	g->mv = restart ? mv : g->mv + (mv - g->mv) * SMOOTHING;

	int pct = battery_percent(g->mv);

	if (state == BATTERY_FULL) {
		g->percent = 100;
		return;
	}
	if (state == BATTERY_CHARGING && pct > 99) {
		pct = 99; /* the voltage gets to 4.2 V well before the battery is full */
	}

	/* Voltage wobbles, so between plugging and unplugging the number goes one way, up or down. */
	int step = pct - g->percent;
	int wrong_way = state == BATTERY_CHARGING ? -step : step;

	if (restart || wrong_way <= 0 || wrong_way >= REBOUND_PCT) {
		g->percent = pct;
	}
}

bool battery_led_on(const struct battery_gauge *g, uint32_t now_ms)
{
	uint32_t t = now_ms % LED_PERIOD_MS;

	if ((g->state != BATTERY_DISCHARGING && g->state != BATTERY_NOT_CHARGING) ||
	    g->percent >= BATTERY_LOW_PCT) {
		return false;
	}
	if (g->percent >= BATTERY_CRITICAL_PCT) {
		return t < 500;
	}
	return t < 100 || (t >= 250 && t < 350);
}
