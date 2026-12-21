/* Shared between the main loop, the stored configuration and the shell. */
#ifndef APP_H
#define APP_H

#include <stdbool.h>
#include <stdint.h>

#include "pedal_core.h"
#include "remote_proto.h"

/* Stored configuration (settings key "pedal/cfg"), loaded with the Bluetooth bonds at boot. */
void cfg_get(struct pedal_cfg *out);
/* Locks the configuration for changing; cfg_unlock saves it and tells the main loop. */
struct pedal_cfg *cfg_lock(void);
void cfg_unlock(void);
/* The same, but saves once changes have stopped for a second, for a slider being dragged. */
void cfg_unlock_save_later(void);
/* True once after each change, for the main loop. */
bool cfg_take_changed(void);

struct app_status {
	bool ready;        /* calibrated */
	bool calibrating;
	bool cal_up;       /* calibrating, waiting for toes up */
	enum cal_result cal_result;
	bool frozen;
	bool picking_up;
	float angle_deg;   /* from rest */
	float range_deg;   /* calibrated travel */
	float yaw_dps;
	int live;          /* value for the current foot position */
	int out;           /* value last sent or held */
	uint32_t samples;
	uint32_t irqs;
};

void app_get_status(struct app_status *out);
void app_start_calibration(void);
void app_toggle_freeze(void);
void app_set_stream(bool on);
/* Sends a value as if the pedal moved there, for MIDI mapping. Returns the send result. */
int app_send_test(uint8_t value);

#endif
