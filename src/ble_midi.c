/*
 * BLE-MIDI: one service with one characteristic that carries MIDI messages in notifications, each
 * packet starting with a header byte and a timestamp byte (13-bit millisecond clock).
 *
 * At most MAX_IN_FLIGHT notifications are queued. The caller keeps the latest value and retries, so a
 * slow link sends fewer, newer values instead of building up delay. Each connection is a link of its own.
 */
#include "ble_midi.h"

#include "ble_hosts.h"

#include <errno.h>
#include <string.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/atomic.h>

LOG_MODULE_REGISTER(ble_midi, LOG_LEVEL_INF);

#define MIDI_IO_UUID BT_UUID_128_ENCODE(0x7772e5db, 0x3868, 0x4112, 0xa1a9, 0xf2669d106bf3)
#define MAX_IN_FLIGHT 2

BUILD_ASSERT(BLE_MIDI_LINKS == CONFIG_BT_MAX_CONN);
/* A full queue would make the main loop wait, so both links and the stack's own messages must fit. */
BUILD_ASSERT(CONFIG_BT_BUF_ACL_TX_COUNT >= BLE_MIDI_LINKS * MAX_IN_FLIGHT + 4);

static struct bt_uuid_128 midi_service_uuid = BT_UUID_INIT_128(BLE_MIDI_SERVICE_UUID);
static struct bt_uuid_128 midi_io_uuid = BT_UUID_INIT_128(MIDI_IO_UUID);

struct link {
	struct bt_conn *conn;
	atomic_t in_flight;
	atomic_t sent;
	atomic_t busy;
	struct midi_rx rx;
};

static struct link links[BLE_MIDI_LINKS]; /* by bt_conn_index */
static struct k_spinlock links_lock;      /* for links[].conn */
static const struct midi_rx_handlers *const *rx_handlers;

/* The link's connection with a reference to give back, or NULL. */
static struct bt_conn *link_conn(int link)
{
	k_spinlock_key_t key = k_spin_lock(&links_lock);
	struct bt_conn *conn = links[link].conn ? bt_conn_ref(links[link].conn) : NULL;

	k_spin_unlock(&links_lock, key);
	return conn;
}

/* The spec asks for reads to return an empty packet. */
static ssize_t midi_read(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf, uint16_t len,
			 uint16_t offset)
{
	return bt_gatt_attr_read(conn, attr, buf, len, offset, NULL, 0);
}

static ssize_t midi_write(struct bt_conn *conn, const struct bt_gatt_attr *attr, const void *buf,
			  uint16_t len, uint16_t offset, uint8_t flags)
{
	if (offset != 0) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
	}
	int link = bt_conn_index(conn);

	midi_rx_packet(&links[link].rx, rx_handlers[link], buf, len);
	return len;
}

BT_GATT_SERVICE_DEFINE(midi_svc, BT_GATT_PRIMARY_SERVICE(&midi_service_uuid),
		       BT_GATT_CHARACTERISTIC(&midi_io_uuid.uuid,
					      BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE_WITHOUT_RESP |
						      BT_GATT_CHRC_NOTIFY,
					      BT_GATT_PERM_READ | BT_GATT_PERM_WRITE, midi_read,
					      midi_write, NULL),
		       BT_GATT_CCC(NULL, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE), );

static void connected(struct bt_conn *conn, uint8_t err)
{
	struct link *link = &links[bt_conn_index(conn)];
	struct bt_conn_info info;

	if (err) {
		LOG_WRN("connection failed (0x%02x)", err);
		return;
	}
	atomic_set(&link->in_flight, 0);
	atomic_set(&link->sent, 0);
	atomic_set(&link->busy, 0);
	midi_rx_reset(&link->rx);

	k_spinlock_key_t key = k_spin_lock(&links_lock);

	link->conn = bt_conn_ref(conn);
	k_spin_unlock(&links_lock, key);
	if (bt_conn_get_info(conn, &info) == 0) {
		LOG_INF("connected, interval %u us", info.le.interval_us);
	}
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	struct link *link = &links[bt_conn_index(conn)];

	LOG_INF("disconnected (reason 0x%02x)", reason);

	k_spinlock_key_t key = k_spin_lock(&links_lock);
	struct bt_conn *old = link->conn;

	link->conn = NULL;
	k_spin_unlock(&links_lock, key);
	if (old) {
		bt_conn_unref(old);
	}
}

static void le_param_updated(struct bt_conn *conn, uint16_t interval, uint16_t latency,
			     uint16_t timeout)
{
	LOG_INF("connection interval now %u us, latency %u", interval * 1250U, latency);
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
	.connected = connected,
	.disconnected = disconnected,
	.le_param_updated = le_param_updated,
};

static void notify_done(struct bt_conn *conn, void *user_data)
{
	atomic_dec(&links[bt_conn_index(conn)].in_flight);
}

static bool listening(struct bt_conn *conn)
{
	return bt_gatt_is_subscribed(conn, &midi_svc.attrs[1], BT_GATT_CCC_NOTIFY);
}

/* Queues a packet if the link has a listener and at most max_queued packets are still going out. */
static int notify(int index, const uint8_t *packet, size_t len, int max_queued)
{
	struct link *link = &links[index];
	struct bt_conn *conn = link_conn(index);
	int err;

	if (!conn) {
		return -ENOTCONN;
	}
	if (!listening(conn)) {
		err = -ENOTCONN;
	} else if (atomic_get(&link->in_flight) > max_queued) {
		err = -EBUSY;
	} else {
		struct bt_gatt_notify_params params = {
			.attr = &midi_svc.attrs[1],
			.data = packet,
			.len = len,
			.func = notify_done,
		};

		atomic_inc(&link->in_flight);
		err = bt_gatt_notify_cb(conn, &params);
		if (err) {
			atomic_dec(&link->in_flight);
			err = err == -ENOMEM ? -EBUSY : err;
		}
	}
	bt_conn_unref(conn);
	return err;
}

int ble_midi_send_cc(int link, uint8_t channel, uint8_t cc, uint8_t value)
{
	uint16_t ts = k_uptime_get_32() & 0x1fff;
	uint8_t packet[] = {
		0x80 | (ts >> 7),
		0x80 | (ts & 0x7f),
		0xb0 | (channel & 0x0f),
		cc & 0x7f,
		value & 0x7f,
	};
	int err = notify(link, packet, sizeof(packet), MAX_IN_FLIGHT - 1);

	if (err == 0) {
		atomic_inc(&links[link].sent);
	} else if (err == -EBUSY) {
		atomic_inc(&links[link].busy);
	}
	return err;
}

int ble_midi_send_sysex(int link, const uint8_t *data, size_t len)
{
	if (len > BLE_MIDI_SYSEX_MAX) {
		return -EMSGSIZE;
	}

	uint16_t ts = k_uptime_get_32() & 0x1fff;
	uint8_t packet[BLE_MIDI_SYSEX_MAX + 5];
	size_t n = 0;

	packet[n++] = 0x80 | (ts >> 7);
	packet[n++] = 0x80 | (ts & 0x7f);
	packet[n++] = 0xf0;
	memcpy(&packet[n], data, len);
	n += len;
	packet[n++] = 0x80 | (ts & 0x7f);
	packet[n++] = 0xf7;
	return notify(link, packet, n, 0);
}

unsigned int ble_midi_listening(void)
{
	unsigned int bits = 0;

	for (int i = 0; i < BLE_MIDI_LINKS; i++) {
		struct bt_conn *conn = link_conn(i);

		if (conn) {
			bits |= listening(conn) ? BIT(i) : 0;
			bt_conn_unref(conn);
		}
	}
	return bits;
}

void ble_midi_get_status(int link, struct ble_midi_status *out)
{
	struct bt_conn *conn = link_conn(link);
	struct bt_conn_info info;

	*out = (struct ble_midi_status){
		.connected = conn != NULL,
		.sent = atomic_get(&links[link].sent),
		.busy = atomic_get(&links[link].busy),
	};
	if (!conn) {
		return;
	}
	out->subscribed = listening(conn);
	if (bt_conn_get_info(conn, &info) == 0) {
		out->interval_us = info.le.interval_us;
		out->encrypted = info.security.level >= BT_SECURITY_L2;
	}
	bt_conn_unref(conn);
}

int ble_midi_init(const struct midi_rx_handlers *const handlers[BLE_MIDI_LINKS])
{
	rx_handlers = handlers;
	ble_hosts_init();

	int err = bt_enable(NULL);

	if (err) {
		LOG_ERR("Bluetooth failed to start (%d)", err);
		return err;
	}
	settings_load();
	ble_hosts_start();
	return 0;
}
