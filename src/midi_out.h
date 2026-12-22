/*
 * Where MIDI goes: over USB while a computer is using the pedal's USB MIDI device, otherwise over Bluetooth.
 * Normally only one gets the controller values, so a computer connected both ways doesn't receive them
 * twice. The send_both setting sends them to both, for different devices: the pedal can't tell. All
 * Bluetooth connections are different devices, so they always get the same.
 *
 * No Zephyr dependencies, so the host tests can build it.
 */
#ifndef MIDI_OUT_H
#define MIDI_OUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Connections as bits, so they can be combined: USB, then each Bluetooth link. */
#define MIDI_ROUTE_NONE 0u
#define MIDI_ROUTE_USB (1u << 0)
#define MIDI_ROUTE_BLUETOOTH(link) (1u << (1 + (link)))

/* The connections that get controller values now. */
unsigned int midi_out_routes(bool send_both);

/* For the main loop. Sets the current controller value; midi_out_poll sends it. */
void midi_out_set_value(uint8_t value);
/*
 * Sends the current value to every connection that doesn't have it yet, including one that has just joined.
 * A busy connection gets the newest value once it's free and doesn't hold up the others. Returns true when
 * nothing is waiting.
 */
bool midi_out_poll(bool send_both, uint8_t channel, uint8_t cc);

/* Sends one message to the given connections. Returns those that were busy and didn't take it. */
unsigned int midi_out_cc(unsigned int routes, uint8_t channel, uint8_t cc, uint8_t value);
/*
 * Answers go back the way the question came, so the route is given. The message is without F0 and F7.
 * Returns 0, -ENOTCONN when nobody is listening, or -EBUSY when earlier messages are still going out.
 */
int midi_out_sysex(unsigned int route, const uint8_t *data, size_t len);

#endif
