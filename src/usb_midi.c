#define DT_DRV_COMPAT toe_pedal_console_mux

#include "usb_midi.h"

#include <errno.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/ring_buffer.h>

#include "remote_proto.h"
#include "serial_link.h"

LOG_MODULE_REGISTER(usb_midi, LOG_LEVEL_INF);

#define MESSAGE_MAX (REMOTE_MSG_MAX + 2)

struct message {
	uint8_t len;
	uint8_t bytes[MESSAGE_MAX];
};

static const struct device *const uart = DEVICE_DT_GET(DT_INST_PHANDLE(0, uart));

RING_BUF_DECLARE(console_rx, 256);
RING_BUF_DECLARE(midi_rx_bytes, 256);
/* Two waiting messages at most: the main loop then keeps only its newest value. */
K_MSGQ_DEFINE(tx_queue, sizeof(struct message), 2, 1);

static struct link_decoder decoder;
static struct midi_rx parser;
static const struct midi_rx_handlers *rx_handlers;
static atomic_t link_up;
static atomic_t last_beat;

static void parse_received(struct k_work *work)
{
	uint8_t b;

	while (ring_buf_get(&midi_rx_bytes, &b, 1) == 1) {
		midi_rx_byte(&parser, rx_handlers, b);
	}
}

static K_WORK_DEFINE(rx_work, parse_received);

static void on_link_byte(uint8_t b)
{
	if (b == LINK_UP) {
		atomic_set(&last_beat, k_uptime_get_32());
		atomic_set(&link_up, 1);
		return;
	}
	if (b == LINK_DOWN) {
		atomic_set(&link_up, 0);
		return;
	}

	int midi = link_decode(&decoder, b);

	if (midi >= 0 && rx_handlers) {
		uint8_t byte = midi;

		ring_buf_put(&midi_rx_bytes, &byte, 1);
		k_work_submit(&rx_work);
	}
}

static void uart_isr(const struct device *dev, void *user_data)
{
	uint8_t buf[16];

	while (uart_irq_update(dev) && uart_irq_rx_ready(dev)) {
		int n = uart_fifo_read(dev, buf, sizeof(buf));

		if (n <= 0) {
			break;
		}
		for (int i = 0; i < n; i++) {
			if (link_is_text(buf[i])) {
				ring_buf_put(&console_rx, &buf[i], 1);
			} else {
				on_link_byte(buf[i]);
			}
		}
	}
}

/* The console's side of the serial line, as a UART device for Zephyr's console and shell. */
static int console_poll_in(const struct device *dev, unsigned char *c)
{
	return ring_buf_get(&console_rx, c, 1) == 1 ? 0 : -1;
}

static void console_poll_out(const struct device *dev, unsigned char c)
{
	uart_poll_out(uart, link_is_text(c) ? c : '?');
}

static DEVICE_API(uart, console_api) = {
	.poll_in = console_poll_in,
	.poll_out = console_poll_out,
};

static int console_init(const struct device *dev)
{
	if (!device_is_ready(uart)) {
		return -ENODEV;
	}

	int err = uart_irq_callback_set(uart, uart_isr);

	if (err) {
		return err;
	}
	uart_irq_rx_enable(uart);
	return 0;
}

/* After the UART (50) and before the console that uses it (60). */
DEVICE_DT_INST_DEFINE(0, console_init, NULL, NULL, NULL, PRE_KERNEL_1, 55, &console_api);
BUILD_ASSERT(IS_ENABLED(CONFIG_UART_INTERRUPT_DRIVEN));
BUILD_ASSERT(CONFIG_SERIAL_INIT_PRIORITY < 55 && CONFIG_CONSOLE_INIT_PRIORITY > 55);

/* Sending waits for the serial line, about 0.5 ms for a controller message, so the main loop doesn't do it. */
static void tx_thread(void *a, void *b, void *c)
{
	struct message msg;
	uint8_t out[2];

	for (;;) {
		k_msgq_get(&tx_queue, &msg, K_FOREVER);
		for (int i = 0; i < msg.len; i++) {
			link_encode(msg.bytes[i], out);
			uart_poll_out(uart, out[0]);
			uart_poll_out(uart, out[1]);
		}
	}
}

K_THREAD_DEFINE(usb_midi_tx, 768, tx_thread, NULL, NULL, NULL, 5, 0, 0);

void usb_midi_init(const struct midi_rx_handlers *handlers)
{
	midi_rx_reset(&parser);
	rx_handlers = handlers;
}

bool usb_midi_connected(void)
{
	return atomic_get(&link_up) &&
	       k_uptime_get_32() - (uint32_t)atomic_get(&last_beat) < LINK_TIMEOUT_MS;
}

static int send(const struct message *msg)
{
	if (!usb_midi_connected()) {
		return -ENOTCONN;
	}
	return k_msgq_put(&tx_queue, msg, K_NO_WAIT) ? -EBUSY : 0;
}

int usb_midi_send_cc(uint8_t channel, uint8_t cc, uint8_t value)
{
	const struct message msg = {
		.len = 3,
		.bytes = {0xb0 | (channel & 0x0f), cc & 0x7f, value & 0x7f},
	};

	return send(&msg);
}

int usb_midi_send_sysex(const uint8_t *data, size_t len)
{
	struct message msg = {.len = len + 2};

	if (len > REMOTE_MSG_MAX) {
		return -EMSGSIZE;
	}
	if (k_msgq_num_used_get(&tx_queue) > 0 && usb_midi_connected()) {
		return -EBUSY;
	}
	msg.bytes[0] = 0xf0;
	memcpy(&msg.bytes[1], data, len);
	msg.bytes[len + 1] = 0xf7;
	return send(&msg);
}
