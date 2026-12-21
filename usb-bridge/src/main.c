/*
 * Firmware for the SAMD11 USB chip on the XIAO nRF54LM20A V1.0. The USB-C connector reaches only this chip,
 * so it gives the pedal its USB: a MIDI port, a serial console, and the CMSIS-DAP debugger that flashes the
 * nRF54. MIDI and console share the serial line to the nRF54 as described in src/serial_link.h.
 *
 * Built on free-dap, Copyright (c) 2017-2022 Alex Taradov, BSD-3-Clause; clock setup, serial number and the
 * debugger task are from its platform/samd11/main.c.
 */
#include <stdalign.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "dap.h"
#include "dap_config.h"
#include "hal_config.h"
#include "midi_events.h"
#include "nvm_data.h"
#include "samd11.h"
#include "serial_link.h"
#include "uart.h"
#include "usb.h"
#include "usb_cdc.h"
#include "usb_descriptors.h"
#include "usb_std.h"

#define PACKET 64
#define CONSOLE_RING 256  /* power of two */
#define CONSOLE_WAIT_MS 2 /* gathers console output into fewer packets */
#define NO_SOF_MS 20      /* the computer sends a start of frame every 1 ms unless it sleeps */

static uint32_t now_ms;

/* Set when the computer configures the device, cleared by a bus reset. */
static bool configured;
static bool computer; /* configured and awake */

/* USB reads and writes these directly. */
static alignas(4) uint8_t dap_rx[DAP_CONFIG_PACKET_SIZE], dap_req[DAP_CONFIG_PACKET_SIZE];
static alignas(4) uint8_t dap_resp[DAP_CONFIG_PACKET_SIZE];
static alignas(4) uint8_t console_out[PACKET], console_in[PACKET];
static alignas(4) uint8_t midi_out[MIDI_USB_PACKET], midi_in[MIDI_USB_PACKET];

static int dap_rx_size;
static bool dap_resp_free;

/* Console: from the computer (out) and to it (in) */
static int console_out_size, console_out_pos;
static bool console_in_free, console_open;
static uint8_t console_ring[CONSOLE_RING];
static uint16_t console_wr, console_rd;
static uint32_t console_last_ms;

/* MIDI: from the computer (out) and to it (in) */
static int midi_out_size, midi_out_pos;
static bool midi_in_free;
static struct link_decoder decoder;
static struct midi_packer packer;
static struct midi_queue midi_queue;

static void clock_init(void)
{
	NVMCTRL->CTRLB.reg = NVMCTRL_CTRLB_RWS(1);
	SYSCTRL->INTFLAG.reg = SYSCTRL_INTFLAG_BOD33RDY | SYSCTRL_INTFLAG_BOD33DET | SYSCTRL_INTFLAG_DFLLRDY;

	uint32_t coarse = NVM_READ_CAL(NVM_DFLL48M_COARSE_CAL);
	uint32_t fine = NVM_READ_CAL(NVM_DFLL48M_FINE_CAL);

	SYSCTRL->DFLLCTRL.reg = 0; /* errata 9905 */
	while (!(SYSCTRL->PCLKSR.reg & SYSCTRL_PCLKSR_DFLLRDY)) {
	}
	SYSCTRL->DFLLMUL.reg = SYSCTRL_DFLLMUL_MUL(48000);
	SYSCTRL->DFLLVAL.reg = SYSCTRL_DFLLVAL_COARSE(coarse) | SYSCTRL_DFLLVAL_FINE(fine);
	SYSCTRL->DFLLCTRL.reg = SYSCTRL_DFLLCTRL_ENABLE | SYSCTRL_DFLLCTRL_USBCRM | SYSCTRL_DFLLCTRL_MODE |
				SYSCTRL_DFLLCTRL_CCDIS;
	while (!(SYSCTRL->PCLKSR.reg & SYSCTRL_PCLKSR_DFLLRDY)) {
	}

	GCLK->GENCTRL.reg = GCLK_GENCTRL_ID(0) | GCLK_GENCTRL_SRC(GCLK_SOURCE_DFLL48M) |
			    GCLK_GENCTRL_RUNSTDBY | GCLK_GENCTRL_GENEN;
	while (GCLK->STATUS.reg & GCLK_STATUS_SYNCBUSY) {
	}

	SysTick->VAL = 0;
	SysTick->LOAD = F_CPU / 1000 - 1;
	SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
}

/* The same hash of the chip's ID as free-dap, so the number doesn't change with this firmware. */
static void serial_number_init(void)
{
	static const uint32_t words[4] = {0x0080a00c, 0x0080a040, 0x0080a044, 0x0080a048};
	uint32_t sn = 5381;

	for (int i = 0; i < 4; i++) {
		uint32_t w = *(volatile uint32_t *)words[i];

		for (int j = 0; j < 4; j++) {
			sn = ((sn << 5) + sn) ^ ((w >> (8 * j)) & 0xff);
		}
	}
	for (int i = 0; i < 8; i++) {
		usb_serial_number[i] = "0123456789ABCDEF"[(sn >> (i * 4)) & 0xf];
	}
	usb_serial_number[8] = '\0';
}

/* ---- USB events ---- */

static void on_dap_sent(void)
{
	dap_resp_free = true;
}

static void on_dap_received(int size)
{
	dap_rx_size = size;
}

static void on_midi_sent(void)
{
	midi_in_free = true;
}

static void on_midi_received(int size)
{
	midi_out_pos = 0;
	midi_out_size = size & ~3;
	if (midi_out_size == 0) {
		usb_recv(USB_MIDI_EP_RECV, midi_out, sizeof(midi_out));
	}
}

void usb_cdc_send_callback(void)
{
	console_in_free = true;
}

void usb_cdc_recv_callback(int size)
{
	console_out_pos = 0;
	console_out_size = size;
	if (size == 0) {
		usb_cdc_recv(console_out, sizeof(console_out));
	}
}

/* The line to the nRF54 always runs at LINK_BAUD, whatever speed the computer asks for. */
void usb_cdc_line_coding_updated(usb_cdc_line_coding_t *line_coding)
{
	(void)line_coding;
}

void usb_cdc_control_line_state_update(int line_state)
{
	console_open = line_state & USB_CDC_CTRL_SIGNAL_DTE_PRESENT;
	console_rd = console_wr; /* nothing from before it was opened */
}

void usb_cdc_send_break(int duration)
{
	(void)duration;
}

void usb_reset_callback(void)
{
	configured = false;
	console_open = false;
}

void usb_configuration_callback(int config)
{
	(void)config;

	usb_set_send_callback(USB_BULK_EP_SEND, on_dap_sent);
	usb_set_recv_callback(USB_BULK_EP_RECV, on_dap_received);
	usb_set_send_callback(USB_MIDI_EP_SEND, on_midi_sent);
	usb_set_recv_callback(USB_MIDI_EP_RECV, on_midi_received);

	dap_rx_size = 0;
	dap_resp_free = true;
	console_out_size = 0;
	console_in_free = true;
	midi_out_size = 0;
	midi_in_free = true;
	memset(&midi_queue, 0, sizeof(midi_queue));

	usb_recv(USB_BULK_EP_RECV, dap_rx, sizeof(dap_rx));
	usb_cdc_recv(console_out, sizeof(console_out));
	usb_recv(USB_MIDI_EP_RECV, midi_out, sizeof(midi_out));
	configured = true;
}

/* ---- Tasks, polled in turn ---- */

static void time_task(void)
{
	if (SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) {
		now_ms++;
	}
}

static void dap_task(void)
{
	if (!dap_resp_free || dap_rx_size == 0) {
		return;
	}

	int size = dap_rx_size;

	dap_rx_size = 0;
	memcpy(dap_req, dap_rx, size);
	usb_recv(USB_BULK_EP_RECV, dap_rx, sizeof(dap_rx));

	size = dap_process_request(dap_req, size, dap_resp, sizeof(dap_resp));
	dap_resp_free = false;
	usb_send(USB_BULK_EP_SEND, dap_resp, size);
}

/* Sorts what the nRF54 sends into console text and MIDI, whether or not anyone reads either. */
static void from_pedal_task(void)
{
	uint8_t b, event[4];

	while (uart_read(&b)) {
		if (link_is_text(b)) {
			if (console_open && (uint16_t)(console_wr - console_rd) < CONSOLE_RING) {
				console_ring[console_wr++ % CONSOLE_RING] = b;
				console_last_ms = now_ms;
			}
			continue;
		}

		int midi = link_decode(&decoder, b);

		if (midi >= 0 && midi_pack(&packer, midi, event)) {
			midi_queue_push(&midi_queue, event);
		}
	}
}

static void to_computer_task(void)
{
	if (!configured) {
		return;
	}
	if (midi_in_free) {
		int size = midi_queue_take(&midi_queue, midi_in);

		if (size > 0) {
			midi_in_free = false;
			usb_send(USB_MIDI_EP_SEND, midi_in, size);
		}
	}

	int waiting = (uint16_t)(console_wr - console_rd);

	if (console_in_free && waiting > 0 && (waiting >= PACKET || now_ms - console_last_ms >= CONSOLE_WAIT_MS)) {
		/* Never a full packet, so no empty one is needed to mark the end. */
		int size = waiting < PACKET - 1 ? waiting : PACKET - 1;

		for (int i = 0; i < size; i++) {
			console_in[i] = console_ring[console_rd++ % CONSOLE_RING];
		}
		console_in_free = false;
		usb_cdc_send(console_in, size);
	}
}

/* Passes on what the computer sent as the serial line has room. Until then the computer has to wait. */
static void to_pedal_task(void)
{
	while (midi_out_pos < midi_out_size) {
		const uint8_t *event = &midi_out[midi_out_pos];
		int n = midi_event_length(event);
		uint8_t link[2];

		if (uart_tx_room() < 2 * n) {
			return;
		}
		for (int i = 0; i < n; i++) {
			link_encode(event[1 + i], link);
			uart_write(link[0]);
			uart_write(link[1]);
		}
		midi_out_pos += 4;
		if (midi_out_pos >= midi_out_size) {
			midi_out_size = 0;
			usb_recv(USB_MIDI_EP_RECV, midi_out, sizeof(midi_out));
			return;
		}
	}

	/* Text leaves room for MIDI, so pasting into the console doesn't hold it up for long. */
	while (console_out_pos < console_out_size) {
		if (uart_tx_room() < 128) {
			return;
		}
		if (link_is_text(console_out[console_out_pos])) {
			uart_write(console_out[console_out_pos]);
		}
		if (++console_out_pos >= console_out_size) {
			console_out_size = 0;
			usb_cdc_recv(console_out, sizeof(console_out));
			return;
		}
	}
}

/* Tells the pedal whether a computer is there. */
static void link_task(void)
{
	static uint32_t last_sof_ms, last_beat_ms;
	static uint16_t last_frame;
	uint16_t frame = USB->DEVICE.FNUM.reg;

	if (frame != last_frame) {
		last_frame = frame;
		last_sof_ms = now_ms;
	}

	bool present = configured && now_ms - last_sof_ms < NO_SOF_MS;

	if ((present != computer || now_ms - last_beat_ms >= LINK_BEAT_MS) && uart_tx_room() > 0) {
		computer = present;
		last_beat_ms = now_ms;
		uart_write(present ? LINK_UP : LINK_DOWN);
	}
}

int main(void)
{
	clock_init();
	dap_init();
	serial_number_init();
	uart_init();
	usb_init();
	usb_cdc_init();

	for (;;) {
		time_task();
		usb_task();
		dap_task();
		from_pedal_task();
		to_computer_task();
		to_pedal_task();
		link_task();
	}
}
