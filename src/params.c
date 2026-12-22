#include "params.h"

const struct param_range param_ranges[PARAM_COUNT] = {
	[PARAM_CHANNEL] = {1, 16},
	[PARAM_CC] = {0, 119},
	[PARAM_DEAD_LO] = {0, 30},
	[PARAM_DEAD_HI] = {0, 30},
	[PARAM_CURVE] = {25, 400},
	[PARAM_SMOOTH] = {0, 200},
	[PARAM_FUSION] = {50, 2000},
	[PARAM_SWIVEL] = {0, 1},
	[PARAM_SWIVEL_DPS] = {100, 1000},
	[PARAM_LOOKBACK] = {0, 300},
	[PARAM_PICKUP] = {0, 1},
	[PARAM_PICKUP_WINDOW] = {1, 40},
	[PARAM_SEND_BOTH] = {0, 1},
};

uint16_t param_get(const struct pedal_cfg *cfg, enum pedal_param id)
{
	switch (id) {
	case PARAM_CHANNEL:
		return cfg->channel + 1;
	case PARAM_CC:
		return cfg->cc;
	case PARAM_DEAD_LO:
		return cfg->dead_lo_pct;
	case PARAM_DEAD_HI:
		return cfg->dead_hi_pct;
	case PARAM_CURVE:
		return cfg->curve_x100;
	case PARAM_SMOOTH:
		return cfg->smooth_ms;
	case PARAM_FUSION:
		return cfg->fusion_ms;
	case PARAM_SWIVEL:
		return cfg->swivel_freeze;
	case PARAM_SWIVEL_DPS:
		return cfg->swivel_dps;
	case PARAM_LOOKBACK:
		return cfg->lookback_ms;
	case PARAM_PICKUP:
		return cfg->pickup;
	case PARAM_PICKUP_WINDOW:
		return cfg->pickup_window;
	case PARAM_SEND_BOTH:
		return cfg->send_both;
	case PARAM_COUNT:
		break;
	}
	return 0;
}

bool param_set(struct pedal_cfg *cfg, enum pedal_param id, uint16_t value)
{
	if (id >= PARAM_COUNT || value < param_ranges[id].min || value > param_ranges[id].max) {
		return false;
	}

	switch (id) {
	case PARAM_CHANNEL:
		cfg->channel = value - 1;
		break;
	case PARAM_CC:
		cfg->cc = value;
		break;
	case PARAM_DEAD_LO:
		cfg->dead_lo_pct = value;
		break;
	case PARAM_DEAD_HI:
		cfg->dead_hi_pct = value;
		break;
	case PARAM_CURVE:
		cfg->curve_x100 = value;
		break;
	case PARAM_SMOOTH:
		cfg->smooth_ms = value;
		break;
	case PARAM_FUSION:
		cfg->fusion_ms = value;
		break;
	case PARAM_SWIVEL:
		cfg->swivel_freeze = value;
		break;
	case PARAM_SWIVEL_DPS:
		cfg->swivel_dps = value;
		break;
	case PARAM_LOOKBACK:
		cfg->lookback_ms = value;
		break;
	case PARAM_PICKUP:
		cfg->pickup = value;
		break;
	case PARAM_PICKUP_WINDOW:
		cfg->pickup_window = value;
		break;
	case PARAM_SEND_BOTH:
		cfg->send_both = value;
		break;
	case PARAM_COUNT:
		break;
	}
	return true;
}

void params_reset(struct pedal_cfg *cfg)
{
	struct pedal_cfg fresh;

	pedal_cfg_defaults(&fresh);
	fresh.cal = cfg->cal;
	fresh.cal_valid = cfg->cal_valid;
	*cfg = fresh;
}
