/*
 * The user settings as numbered values with a range, for the shell and the MIDI remote. Plain C with no
 * Zephyr dependencies.
 */
#ifndef PARAMS_H
#define PARAMS_H

#include <stdbool.h>
#include <stdint.h>

#include "pedal_core.h"

/* The numbers are part of the SysEx protocol: only add at the end. All values fit in 14 bits. */
enum pedal_param {
	PARAM_CHANNEL,       /* 1-16 */
	PARAM_CC,
	PARAM_DEAD_LO,       /* % of travel */
	PARAM_DEAD_HI,       /* % of travel */
	PARAM_CURVE,         /* exponent x100 */
	PARAM_SMOOTH,        /* ms */
	PARAM_FUSION,        /* ms */
	PARAM_SWIVEL,        /* 0 or 1 */
	PARAM_SWIVEL_DPS,    /* deg/s */
	PARAM_LOOKBACK,      /* ms */
	PARAM_PICKUP,        /* 0 or 1 */
	PARAM_PICKUP_WINDOW, /* steps */
	PARAM_SEND_BOTH,     /* 0: USB first, else Bluetooth; 1: both at once */
	PARAM_COUNT,
};

struct param_range {
	uint16_t min;
	uint16_t max;
};

extern const struct param_range param_ranges[PARAM_COUNT];

uint16_t param_get(const struct pedal_cfg *cfg, enum pedal_param id);
/* Returns false and changes nothing when the value is out of range. */
bool param_set(struct pedal_cfg *cfg, enum pedal_param id, uint16_t value);
/* Defaults for everything except the calibration. */
void params_reset(struct pedal_cfg *cfg);

#endif
