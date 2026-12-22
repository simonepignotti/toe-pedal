#include "midi_out.h"

#include <errno.h>

#include "ble_midi.h"
#include "usb_midi.h"

static int current = -1;     /* the controller value, -1 before the first one */
static unsigned int joined;  /* connections in use at the last poll */
static unsigned int waiting; /* connections that don't have the current value yet */

unsigned int midi_out_routes(bool send_both)
{
	unsigned int routes = usb_midi_connected() ? MIDI_ROUTE_USB : MIDI_ROUTE_NONE;

	if ((send_both || routes == MIDI_ROUTE_NONE) && ble_midi_listening()) {
		routes |= MIDI_ROUTE_BLUETOOTH;
	}
	return routes;
}

void midi_out_set_value(uint8_t value)
{
	current = value;
	waiting = joined;
}

bool midi_out_poll(bool send_both, uint8_t channel, uint8_t cc)
{
	unsigned int routes = midi_out_routes(send_both);

	waiting = (waiting | (routes & ~joined)) & routes;
	joined = routes;
	if (current < 0) {
		waiting = 0;
	}
	if (waiting) {
		waiting = midi_out_cc(waiting, channel, cc, (uint8_t)current);
	}
	return waiting == 0;
}

unsigned int midi_out_cc(unsigned int routes, uint8_t channel, uint8_t cc, uint8_t value)
{
	unsigned int busy = 0;

	if ((routes & MIDI_ROUTE_USB) && usb_midi_send_cc(channel, cc, value) == -EBUSY) {
		busy |= MIDI_ROUTE_USB;
	}
	if ((routes & MIDI_ROUTE_BLUETOOTH) && ble_midi_send_cc(channel, cc, value) == -EBUSY) {
		busy |= MIDI_ROUTE_BLUETOOTH;
	}
	return busy;
}

int midi_out_sysex(enum midi_route route, const uint8_t *data, size_t len)
{
	switch (route) {
	case MIDI_ROUTE_USB:
		return usb_midi_send_sysex(data, len);
	case MIDI_ROUTE_BLUETOOTH:
		return ble_midi_send_sysex(data, len);
	default:
		return -ENOTCONN;
	}
}
