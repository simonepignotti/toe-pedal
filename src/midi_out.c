#include "midi_out.h"

#include <errno.h>

#include "ble_midi.h"
#include "usb_midi.h"

enum midi_route midi_out_route(void)
{
	if (usb_midi_connected()) {
		return MIDI_ROUTE_USB;
	}
	return ble_midi_listening() ? MIDI_ROUTE_BLUETOOTH : MIDI_ROUTE_NONE;
}

int midi_out_cc(uint8_t channel, uint8_t cc, uint8_t value)
{
	switch (midi_out_route()) {
	case MIDI_ROUTE_USB:
		return usb_midi_send_cc(channel, cc, value);
	case MIDI_ROUTE_BLUETOOTH:
		return ble_midi_send_cc(channel, cc, value);
	default:
		return -ENOTCONN;
	}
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
