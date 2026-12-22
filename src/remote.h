/* Control from the host over MIDI: notes on channel 16, and the SysEx messages in remote_proto.h. */
#ifndef REMOTE_H
#define REMOTE_H

#include <stdbool.h>
#include <stdint.h>

#include "ble_midi.h"
#include "midi_rx.h"
#include "pedal_core.h"

/* For MIDI from each connection. May be called from different threads. */
extern const struct midi_rx_handlers *const remote_bluetooth_handlers[BLE_MIDI_LINKS];
extern const struct midi_rx_handlers remote_usb_handlers;

/*
 * For the main loop, after each sample. Sends at most one waiting SysEx message, and only when link_free:
 * controller values go first.
 */
void remote_poll(const struct pedal_cfg *cfg, uint32_t now_ms, bool link_free);

#endif
