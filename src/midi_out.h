/*
 * Where MIDI goes: over USB while a computer is using the pedal's USB MIDI device, otherwise over Bluetooth.
 * Only one gets the controller values, so a computer connected both ways doesn't receive them twice.
 */
#ifndef MIDI_OUT_H
#define MIDI_OUT_H

#include <stddef.h>
#include <stdint.h>

enum midi_route {
	MIDI_ROUTE_NONE,
	MIDI_ROUTE_BLUETOOTH,
	MIDI_ROUTE_USB,
};

enum midi_route midi_out_route(void);

/* Return 0, -ENOTCONN when nobody is listening, or -EBUSY when earlier messages are still going out. */
int midi_out_cc(uint8_t channel, uint8_t cc, uint8_t value);
/* Answers go back the way the question came, so the route is given. The message is without F0 and F7. */
int midi_out_sysex(enum midi_route route, const uint8_t *data, size_t len);

#endif
