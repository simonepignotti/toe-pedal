/*
 * Keeps the table of Bluetooth hosts up to date. Everything that touches the table or the stored names runs
 * on the system work queue; the Bluetooth callbacks only note what happened and queue that work.
 */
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

#include "ble_midi.h"

LOG_MODULE_REGISTER(ble_hosts, LOG_LEVEL_INF);

/*
 * Before pairing a host may refuse to tell its name, or give a general one: a Mac says just "Mac". So the
 * name is read once more after each security change, and otherwise late, for hosts that never pair.
 */
#define NAME_AFTER_SECURITY K_MSEC(300)
#define NAME_WITHOUT_SECURITY K_SECONDS(3)
#define NAME_RETRY K_SECONDS(1)
#define NAME_TRIES 3

#define OPEN_TIME K_MINUTES(2)
/* Slower while playing, to leave the radio to the connection. In units of 0.625 ms. */
#define PAIRED_ONLY_INTERVAL_MIN 400
#define PAIRED_ONLY_INTERVAL_MAX 480

BUILD_ASSERT(HOST_SLOTS >= CONFIG_BT_MAX_PAIRED + CONFIG_BT_MAX_CONN);
/* The radio must be able to recognise every paired device, also by its changing private address. */
BUILD_ASSERT(CONFIG_BT_MAX_PAIRED <= CONFIG_BT_CTLR_FAL_SIZE && CONFIG_BT_MAX_PAIRED <= CONFIG_BT_CTLR_RL_SIZE);

struct link {
	struct bt_conn *conn;
	char name[HOST_NAME_MAX];
	int tries;
	bool wanted; /* the name should be read, again if there is one */
	bool reading;
	struct bt_gatt_read_params read;
	struct k_work_delayable name_work;
};

enum action {
	ACTION_DISCONNECT,
	ACTION_FORGET,
	ACTION_DISCONNECT_ALL,
	ACTION_FORGET_ALL,
	ACTION_OPEN,
};

struct request {
	uint8_t action;
	uint8_t slot;
	uint16_t tag;
};

static struct link links[CONFIG_BT_MAX_CONN]; /* by bt_conn_index */
static struct host_table table;
static K_MUTEX_DEFINE(lock); /* links and table; never held while calling the Bluetooth stack */
static atomic_t changed;
static const struct bt_uuid_16 name_uuid = BT_UUID_INIT_16(BT_UUID_GAP_DEVICE_NAME_VAL);

K_MSGQ_DEFINE(requests, sizeof(struct request), 8, 4);

/* ---- The table ---- */

struct list {
	struct host hosts[HOST_SLOTS];
	int count;
};

static void copy_addr(struct host *h, const bt_addr_le_t *addr)
{
	h->addr[0] = addr->type;
	memcpy(&h->addr[1], addr->a.val, sizeof(addr->a.val));
}

static void add_bond(const struct bt_bond_info *info, void *user_data)
{
	struct list *l = user_data;

	if (l->count < HOST_SLOTS) {
		struct host *h = &l->hosts[l->count++];

		h->used = true;
		h->paired = true;
		copy_addr(h, &info->addr);
	}
}

static void add_link(struct list *l, int index, const struct link *link)
{
	struct host h = {.used = true, .connected = true, .link = index};
	int i;

	copy_addr(&h, bt_conn_get_dst(link->conn));
	for (i = 0; i < l->count && memcmp(l->hosts[i].addr, h.addr, sizeof(h.addr)) != 0; i++) {
	}
	if (i == HOST_SLOTS) {
		return;
	}
	if (i == l->count) {
		l->count++;
	}
	h.paired = l->hosts[i].paired;
	memcpy(h.name, link->name, sizeof(h.name));
	l->hosts[i] = h;
}

static struct host_table saved;

static void save_names(void)
{
	struct host_table t;

	k_mutex_lock(&lock, K_FOREVER);
	t = table;
	k_mutex_unlock(&lock);
	for (int s = 0; s < HOST_SLOTS; s++) {
		if (!t.slots[s].paired) {
			memset(&t.slots[s], 0, sizeof(t.slots[s]));
		}
		t.slots[s].connected = false;
		t.slots[s].link = 0;
	}
	if (memcmp(&t, &saved, sizeof(t)) == 0) {
		return;
	}
	saved = t;

	int err = settings_save_one("hosts/table", &t, sizeof(t));

	if (err) {
		LOG_ERR("saving the device names failed (%d)", err);
	}
}

/* ---- Advertising ---- */

static const uint8_t service_uuid[] = {BLE_MIDI_SERVICE_UUID};
static const struct bt_data name_data = BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME,
						sizeof(CONFIG_BT_DEVICE_NAME) - 1);

static atomic_t visibility; /* what is being advertised now, enum ble_visibility */
static bool open_window;    /* new devices are welcome although one is connected; work queue only */

static void close_window(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(close_window_work, close_window);

static void set_visibility(enum ble_visibility v)
{
	if (atomic_set(&visibility, v) != v) {
		atomic_or(&changed, BLE_HOSTS_VISIBILITY_CHANGED);
	}
}

enum ble_visibility ble_hosts_visibility(void)
{
	return atomic_get(&visibility);
}

static int start_open(void)
{
	const struct bt_data ad[] = {
		BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
		BT_DATA(BT_DATA_UUID128_ALL, service_uuid, sizeof(service_uuid)),
	};

	return bt_le_adv_start(BT_LE_ADV_CONN_FAST_2, ad, ARRAY_SIZE(ad), &name_data, 1);
}

/* Only paired devices get an answer when they ask what this is, so others see at most a nameless device. */
static int start_paired_only(const bt_addr_le_t *addrs, int count)
{
	const struct bt_data ad[] = {
		BT_DATA_BYTES(BT_DATA_FLAGS, BT_LE_AD_NO_BREDR),
	};
	const struct bt_data sd[] = {
		BT_DATA(BT_DATA_UUID128_ALL, service_uuid, sizeof(service_uuid)),
		BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME, sizeof(CONFIG_BT_DEVICE_NAME) - 1),
	};
	const uint32_t options = BT_LE_ADV_OPT_CONN | BT_LE_ADV_OPT_FILTER_CONN | BT_LE_ADV_OPT_FILTER_SCAN_REQ;
	int err = bt_le_filter_accept_list_clear();

	for (int i = 0; i < count && !err; i++) {
		err = bt_le_filter_accept_list_add(&addrs[i]);
	}
	if (err) {
		return err;
	}
	return bt_le_adv_start(BT_LE_ADV_PARAM(options, PAIRED_ONLY_INTERVAL_MIN, PAIRED_ONLY_INTERVAL_MAX, NULL),
			       ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));
}

/*
 * Advertises as the table says. Stopping frees a connection object, which brings us here again, so nothing
 * is restarted without a reason.
 */
static void advertise(void)
{
	static bt_addr_le_t listed[CONFIG_BT_MAX_PAIRED];
	static int listed_count;
	bt_addr_le_t others[CONFIG_BT_MAX_PAIRED] = {0};
	int count = 0, connected = 0;
	enum ble_visibility wanted;

	for (int s = 0; s < HOST_SLOTS; s++) {
		const struct host *h = &table.slots[s]; /* only changed on this work queue */

		if (h->used && h->connected) {
			connected++;
		} else if (h->used && h->paired && count < ARRAY_SIZE(others)) {
			others[count].type = h->addr[0];
			memcpy(others[count].a.val, &h->addr[1], sizeof(others[count].a.val));
			count++;
		}
	}
	if (connected >= CONFIG_BT_MAX_CONN) {
		open_window = false;
		k_work_cancel_delayable(&close_window_work);
		wanted = BLE_CLOSED;
	} else if (connected == 0 || open_window) {
		wanted = BLE_OPEN;
	} else {
		wanted = count > 0 ? BLE_PAIRED_ONLY : BLE_CLOSED;
	}

	bool same_list = count == listed_count && memcmp(others, listed, sizeof(others)) == 0;

	if (wanted == atomic_get(&visibility) && (wanted != BLE_PAIRED_ONLY || same_list)) {
		return;
	}
	bt_le_adv_stop();
	set_visibility(wanted); /* before starting: a connection may come in at once and set it to closed */
	if (wanted == BLE_CLOSED) {
		return;
	}
	memcpy(listed, others, sizeof(listed));
	listed_count = count;

	int err = wanted == BLE_OPEN ? start_open() : start_paired_only(others, count);

	if (err) {
		set_visibility(BLE_CLOSED);
		if (err == -ENOMEM) {
			return; /* no connection object yet: tried again when one is freed */
		}
		LOG_ERR("advertising failed to start (%d)", err);
	} else {
		LOG_INF("advertising to %s", wanted == BLE_OPEN ? "any device" : "paired devices");
	}
}

static void close_window(struct k_work *work)
{
	open_window = false;
	advertise();
}

/* ---- Keeping up with changes ---- */

static void refresh(struct k_work *work)
{
	static struct list l;

	memset(&l, 0, sizeof(l));
	bt_foreach_bond(BT_ID_DEFAULT, add_bond, &l);
	k_mutex_lock(&lock, K_FOREVER);
	for (int i = 0; i < ARRAY_SIZE(links); i++) {
		if (links[i].conn) {
			add_link(&l, i, &links[i]);
		}
	}
	atomic_or(&changed, host_table_update(&table, l.hosts, l.count));
	k_mutex_unlock(&lock);
	advertise();
	save_names();
}

static K_WORK_DEFINE(refresh_work, refresh);

/* The table from last time, for the names. The first refresh drops whoever isn't paired any more. */
static int table_set(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg)
{
	struct host_table stored;

	if (strcmp(name, "table") != 0) {
		return -ENOENT;
	}
	if (len != sizeof(stored) || read_cb(cb_arg, &stored, len) != (ssize_t)len) {
		return 0;
	}
	for (int s = 0; s < HOST_SLOTS; s++) {
		stored.slots[s].name[HOST_NAME_MAX - 1] = '\0';
	}
	k_mutex_lock(&lock, K_FOREVER);
	table = stored;
	k_mutex_unlock(&lock);
	saved = stored;
	return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(hosts, "hosts", NULL, table_set, NULL, NULL);

bool ble_hosts_get(int slot, struct host *out)
{
	k_mutex_lock(&lock, K_FOREVER);
	*out = table.slots[slot];
	k_mutex_unlock(&lock);
	return out->used;
}

uint32_t ble_hosts_take_changed(void)
{
	return atomic_clear(&changed);
}

/* ---- Names ---- */

static struct bt_conn *link_conn(int index)
{
	struct bt_conn *conn;

	k_mutex_lock(&lock, K_FOREVER);
	conn = links[index].conn ? bt_conn_ref(links[index].conn) : NULL;
	k_mutex_unlock(&lock);
	return conn;
}

static uint8_t name_read(struct bt_conn *conn, uint8_t err, struct bt_gatt_read_params *params, const void *data,
			 uint16_t length)
{
	struct link *link = CONTAINER_OF(params, struct link, read);

	k_mutex_lock(&lock, K_FOREVER);
	link->reading = false;
	if (err) {
		link->wanted = true;
	} else if (data) {
		size_t n = MIN(length, sizeof(link->name) - 1);

		memset(link->name, 0, sizeof(link->name));
		memcpy(link->name, data, n);
	}
	k_mutex_unlock(&lock);
	if (err) {
		LOG_INF("the device didn't tell its name (0x%02x)", err);
		k_work_reschedule(&link->name_work, NAME_RETRY);
	}
	k_work_submit(&refresh_work);
	return BT_GATT_ITER_STOP;
}

static void read_name(struct k_work *work)
{
	struct link *link = CONTAINER_OF(k_work_delayable_from_work(work), struct link, name_work);
	struct bt_conn *conn = link_conn(ARRAY_INDEX(links, link));
	bool start, busy;

	if (!conn) {
		return;
	}
	k_mutex_lock(&lock, K_FOREVER);
	busy = link->reading;
	start = !busy && link->wanted && link->tries < NAME_TRIES;
	if (start) {
		link->reading = true;
		link->wanted = false;
		link->tries++;
	}
	k_mutex_unlock(&lock);
	if (busy) {
		k_work_reschedule(&link->name_work, NAME_RETRY);
	} else if (start) {
		link->read = (struct bt_gatt_read_params){
			.func = name_read,
			.handle_count = 0,
			.by_uuid = {
				.start_handle = BT_ATT_FIRST_ATTRIBUTE_HANDLE,
				.end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE,
				.uuid = &name_uuid.uuid,
			},
		};
		if (bt_gatt_read(conn, &link->read)) {
			link->reading = false;
			link->wanted = true;
			k_work_reschedule(&link->name_work, NAME_RETRY);
		}
	}
	bt_conn_unref(conn);
}

/* ---- Connections ---- */

static void connected(struct bt_conn *conn, uint8_t err)
{
	struct link *link = &links[bt_conn_index(conn)];

	if (err) {
		return;
	}
	set_visibility(BLE_CLOSED); /* a connection ends advertising */
	k_mutex_lock(&lock, K_FOREVER);
	link->conn = bt_conn_ref(conn);
	memset(link->name, 0, sizeof(link->name));
	link->tries = 0;
	link->wanted = true;
	link->reading = false;
	k_mutex_unlock(&lock);

	/* Asks the host to pair, or to encrypt when it already is. Without pairing the pedal works all the same. */
	int sec_err = bt_conn_set_security(conn, BT_SECURITY_L2);

	if (sec_err) {
		LOG_WRN("asking to pair failed (%d)", sec_err);
	}
	k_work_reschedule(&link->name_work, NAME_WITHOUT_SECURITY);
	k_work_submit(&refresh_work);
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	struct link *link = &links[bt_conn_index(conn)];
	struct bt_conn *old;

	k_mutex_lock(&lock, K_FOREVER);
	old = link->conn;
	link->conn = NULL;
	k_mutex_unlock(&lock);
	k_work_cancel_delayable(&link->name_work);
	if (old) {
		bt_conn_unref(old);
	}
	k_work_submit(&refresh_work);
}

static void recycled(void)
{
	k_work_submit(&refresh_work);
}

static void identity_resolved(struct bt_conn *conn, const bt_addr_le_t *rpa, const bt_addr_le_t *identity)
{
	k_work_submit(&refresh_work);
}

static void security_changed(struct bt_conn *conn, bt_security_t level, enum bt_security_err err)
{
	struct link *link = &links[bt_conn_index(conn)];

	if (err) {
		LOG_WRN("pairing or encryption failed (%s)", bt_security_err_to_str(err));
	} else {
		LOG_INF("security level %d", level);
	}
	link->tries = 0;
	link->wanted = true;
	k_work_reschedule(&link->name_work, NAME_AFTER_SECURITY);
	k_work_submit(&refresh_work);
}

BT_CONN_CB_DEFINE(host_callbacks) = {
	.connected = connected,
	.disconnected = disconnected,
	.recycled = recycled,
	.identity_resolved = identity_resolved,
	.security_changed = security_changed,
};

static void pairing_complete(struct bt_conn *conn, bool bonded)
{
	LOG_INF("paired%s", bonded ? "" : ", but not remembered");
	k_work_submit(&refresh_work);
}

static void pairing_failed(struct bt_conn *conn, enum bt_security_err reason)
{
	LOG_WRN("pairing failed (%s)", bt_security_err_to_str(reason));
}

static void bond_deleted(uint8_t id, const bt_addr_le_t *peer)
{
	k_work_submit(&refresh_work);
}

static struct bt_conn_auth_info_cb auth_callbacks = {
	.pairing_complete = pairing_complete,
	.pairing_failed = pairing_failed,
	.bond_deleted = bond_deleted,
};

void ble_hosts_init(void)
{
	for (int i = 0; i < ARRAY_SIZE(links); i++) {
		k_work_init_delayable(&links[i].name_work, read_name);
	}
	bt_conn_auth_info_cb_register(&auth_callbacks);
}

void ble_hosts_start(void)
{
	k_work_submit(&refresh_work);
}

/* ---- Requests ---- */

static void disconnect_link(int index)
{
	struct bt_conn *conn = link_conn(index);

	if (conn) {
		bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
		bt_conn_unref(conn);
	}
}

static void handle(const struct request *r)
{
	struct host h;

	switch (r->action) {
	case ACTION_DISCONNECT_ALL:
	case ACTION_FORGET_ALL:
		if (r->action == ACTION_FORGET_ALL) {
			bt_unpair(BT_ID_DEFAULT, BT_ADDR_LE_ANY);
		}
		for (int i = 0; i < ARRAY_SIZE(links); i++) {
			disconnect_link(i);
		}
		return;
	case ACTION_OPEN:
		open_window = true;
		k_work_reschedule(&close_window_work, OPEN_TIME);
		advertise();
		return;
	default:
		break;
	}

	if (r->slot >= HOST_SLOTS || !ble_hosts_get(r->slot, &h) || host_tag(&h) != r->tag) {
		LOG_WRN("that device isn't known any more");
		return;
	}
	if (r->action == ACTION_FORGET && h.paired) {
		bt_addr_le_t addr = {.type = h.addr[0]};

		memcpy(addr.a.val, &h.addr[1], sizeof(addr.a.val));
		bt_unpair(BT_ID_DEFAULT, &addr);
	} else if (h.connected) {
		disconnect_link(h.link);
	}
}

static void handle_requests(struct k_work *work)
{
	struct request r;

	while (k_msgq_get(&requests, &r, K_NO_WAIT) == 0) {
		handle(&r);
	}
}

static K_WORK_DEFINE(request_work, handle_requests);

static void request(enum action action, int slot, uint16_t tag)
{
	const struct request r = {.action = action, .slot = slot, .tag = tag};

	if (k_msgq_put(&requests, &r, K_NO_WAIT) == 0) {
		k_work_submit(&request_work);
	}
}

void ble_hosts_disconnect(int slot, uint16_t tag)
{
	request(ACTION_DISCONNECT, slot, tag);
}

void ble_hosts_forget(int slot, uint16_t tag)
{
	request(ACTION_FORGET, slot, tag);
}

void ble_hosts_disconnect_all(void)
{
	request(ACTION_DISCONNECT_ALL, 0, 0);
}

void ble_hosts_forget_all(void)
{
	request(ACTION_FORGET_ALL, 0, 0);
}

void ble_hosts_open(void)
{
	request(ACTION_OPEN, 0, 0);
}
