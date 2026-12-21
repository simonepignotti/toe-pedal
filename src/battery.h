/* Reads the battery through the board's nPM1300 power chip and passes the level to Bluetooth. */
#ifndef BATTERY_H
#define BATTERY_H

#include <stdint.h>

#include "battery_gauge.h"

struct battery_status {
	struct battery_gauge gauge;
	uint8_t charger_error; /* the charger's BCHGERRREASON register, 0 when fine */
};

/* Starts reading in the background. Call after Bluetooth is up. */
void battery_start(void);

void battery_get(struct battery_status *out);

#endif
