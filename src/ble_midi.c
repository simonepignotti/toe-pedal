/*
 * BLE-MIDI: one service with one characteristic that carries MIDI messages in notifications, each
 * packet starting with a header byte and a timestamp byte (13-bit millisecond clock).
 *
 * At most MAX_IN_FLIGHT notifications are queued. The caller keeps the latest value and retries, so a
 * slow link sends fewer, newer values instead of building up delay.
 */
#include "ble_midi.h"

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

#define MIDI_SERVICE_UUID BT_UUID_128_ENCODE(0x03b80e5a, 0xede8, 0x4b33, 0xa751, 0x6ce34ec4c700)
#define MIDI_IO_UUID BT_UUID_128_ENCODE(0x7772e5db, 0x3868, 0x4112, 0xa1a9, 0xf2669d106bf3)
#define MAX_IN_FLIGHT 2

static struct bt_uuid_128 midi_service_uuid = BT_UUID_INIT_128(MIDI_SERVICE_UUID);
static struct bt_uuid_128 midi_io_uuid = BT_UUID_INIT_128(MIDI_IO_UUID);

static struct bt_conn *current_conn;
static bool subscribed;
static atomic_t in_flight;
static atomic_t sent_count;
static atomic_t busy_count;
static struct midi_rx rx;
static const struct midi_rx_handlers *rx_handlers;

static const struct bt_data ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA_BYTES(BT_DATA_UUID128_ALL, MIDI_SERVICE_UUID),
};

static const struct bt_data sd[] = {
	BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME, sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};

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
	midi_rx_packet(&rx, rx_handlers, buf, len);
	return len;
}

static void midi_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	subscribed = value == BT_GATT_CCC_NOTIFY;
	LOG_INF("host %s MIDI notifications", subscribed ? "enabled" : "disabled");
}

BT_GATT_SERVICE_DEFINE(midi_svc, BT_GATT_PRIMARY_SERVICE(&midi_service_uuid),
		       BT_GATT_CHARACTERISTIC(&midi_io_uuid.uuid,
					      BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE_WITHOUT_RESP |
						      BT_GATT_CHRC_NOTIFY,
					      BT_GATT_PERM_READ | BT_GATT_PERM_WRITE, midi_read,
					      midi_write, NULL),
		       BT_GATT_CCC(midi_ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE), );

static void advertise(struct k_work *work)
{
	int err = bt_le_adv_start(BT_LE_ADV_CONN_FAST_2, ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));

	if (err && err != -EALREADY) {
		LOG_ERR("advertising failed to start (%d)", err);
	} else {
		LOG_INF("advertising as \"%s\"", CONFIG_BT_DEVICE_NAME);
	}
}

static K_WORK_DEFINE(advertise_work, advertise);

static void connected(struct bt_conn *conn, uint8_t err)
{
	struct bt_conn_info info;

	if (err) {
		LOG_WRN("connection failed (0x%02x)", err);
		return;
	}
	current_conn = bt_conn_ref(conn);
	atomic_set(&in_flight, 0);
	midi_rx_reset(&rx);
	if (bt_conn_get_info(conn, &info) == 0) {
		LOG_INF("connected, interval %u us", info.le.interval_us);
	}
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	LOG_INF("disconnected (reason 0x%02x)", reason);
	if (current_conn == conn) {
		bt_conn_unref(current_conn);
		current_conn = NULL;
	}
	subscribed = false;
}

static void recycled(void)
{
	k_work_submit(&advertise_work);
}

static void le_param_updated(struct bt_conn *conn, uint16_t interval, uint16_t latency,
			     uint16_t timeout)
{
	LOG_INF("connection interval now %u us, latency %u", interval * 1250U, latency);
}

static void security_changed(struct bt_conn *conn, bt_security_t level, enum bt_security_err err)
{
	if (err) {
		LOG_WRN("pairing failed (%d)", err);
	} else {
		LOG_INF("security level %d", level);
	}
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
	.connected = connected,
	.disconnected = disconnected,
	.recycled = recycled,
	.le_param_updated = le_param_updated,
	.security_changed = security_changed,
};

static void notify_done(struct bt_conn *conn, void *user_data)
{
	atomic_dec(&in_flight);
}

static int notify(const uint8_t *packet, size_t len)
{
	struct bt_gatt_notify_params params = {
		.attr = &midi_svc.attrs[1],
		.data = packet,
		.len = len,
		.func = notify_done,
	};

	atomic_inc(&in_flight);

	/* No connection given: Zephyr sends to the subscribed host, so this never holds a stale pointer. */
	int err = bt_gatt_notify_cb(NULL, &params);

	if (err) {
		atomic_dec(&in_flight);
		return err == -ENOMEM ? -EBUSY : err;
	}
	return 0;
}

int ble_midi_send_cc(uint8_t channel, uint8_t cc, uint8_t value)
{
	if (!subscribed) {
		return -ENOTCONN;
	}
	if (atomic_get(&in_flight) >= MAX_IN_FLIGHT) {
		atomic_inc(&busy_count);
		return -EBUSY;
	}

	uint16_t ts = k_uptime_get_32() & 0x1fff;
	uint8_t packet[] = {
		0x80 | (ts >> 7),
		0x80 | (ts & 0x7f),
		0xb0 | (channel & 0x0f),
		cc & 0x7f,
		value & 0x7f,
	};
	int err = notify(packet, sizeof(packet));

	if (err == 0) {
		atomic_inc(&sent_count);
	}
	return err;
}

int ble_midi_send_sysex(const uint8_t *data, size_t len)
{
	if (!subscribed) {
		return -ENOTCONN;
	}
	if (len > BLE_MIDI_SYSEX_MAX) {
		return -EMSGSIZE;
	}
	if (atomic_get(&in_flight) > 0) {
		return -EBUSY;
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
	return notify(packet, n);
}

bool ble_midi_listening(void)
{
	return subscribed;
}

void ble_midi_get_status(struct ble_midi_status *out)
{
	struct bt_conn *conn = current_conn;
	struct bt_conn_info info;

	*out = (struct ble_midi_status){
		.connected = conn != NULL,
		.subscribed = subscribed,
		.sent = atomic_get(&sent_count),
		.busy = atomic_get(&busy_count),
	};
	if (conn && bt_conn_get_info(conn, &info) == 0) {
		out->interval_us = info.le.interval_us;
		out->encrypted = info.security.level >= BT_SECURITY_L2;
	}
}

void ble_midi_forget_hosts(void)
{
	if (current_conn) {
		bt_conn_disconnect(current_conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
	}
	bt_unpair(BT_ID_DEFAULT, BT_ADDR_LE_ANY);
	LOG_INF("all bonds removed");
}

int ble_midi_init(const struct midi_rx_handlers *handlers)
{
	rx_handlers = handlers;

	int err = bt_enable(NULL);

	if (err) {
		LOG_ERR("Bluetooth failed to start (%d)", err);
		return err;
	}
	settings_load();
	advertise(NULL);
	return 0;
}
