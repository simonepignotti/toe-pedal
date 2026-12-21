#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/atomic.h>

#include "app.h"

LOG_MODULE_REGISTER(config, LOG_LEVEL_INF);

static struct pedal_cfg cfg;
static K_MUTEX_DEFINE(cfg_mutex);
static atomic_t changed;

#define SAVE_DELAY K_SECONDS(1)

static int cfg_set(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg)
{
	struct pedal_cfg stored;

	if (strcmp(name, "cfg") != 0) {
		return -ENOENT;
	}

	/*
	 * Fields are only ever added at the end, so an older, shorter record reads over the defaults.
	 * Version 1 had no pickup_window; its record may still be full size because the field sits in
	 * what used to be padding, so set it explicitly.
	 */
	pedal_cfg_defaults(&stored);
	if (len > sizeof(stored) || read_cb(cb_arg, &stored, len) != (ssize_t)len) {
		LOG_WRN("stored settings unreadable, using defaults");
		return 0;
	}
	if (stored.version == 1) {
		stored.pickup_window = PEDAL_PICKUP_WINDOW_DEFAULT;
		stored.version = PEDAL_CFG_VERSION;
	}
	if (stored.version != PEDAL_CFG_VERSION) {
		LOG_WRN("stored settings are from another version, using defaults");
		return 0;
	}
	k_mutex_lock(&cfg_mutex, K_FOREVER);
	cfg = stored;
	k_mutex_unlock(&cfg_mutex);
	atomic_set(&changed, 1);
	return 0;
}

static int cfg_init(void)
{
	pedal_cfg_defaults(&cfg);
	return 0;
}

SYS_INIT(cfg_init, APPLICATION, 0);
SETTINGS_STATIC_HANDLER_DEFINE(pedal, "pedal", NULL, cfg_set, NULL, NULL);

void cfg_get(struct pedal_cfg *out)
{
	k_mutex_lock(&cfg_mutex, K_FOREVER);
	*out = cfg;
	k_mutex_unlock(&cfg_mutex);
}

struct pedal_cfg *cfg_lock(void)
{
	k_mutex_lock(&cfg_mutex, K_FOREVER);
	return &cfg;
}

static void save(void)
{
	int err = settings_save_one("pedal/cfg", &cfg, sizeof(cfg));

	if (err) {
		LOG_ERR("saving settings failed (%d)", err);
	}
}

static void save_later(struct k_work *work)
{
	k_mutex_lock(&cfg_mutex, K_FOREVER);
	save();
	k_mutex_unlock(&cfg_mutex);
}

static K_WORK_DELAYABLE_DEFINE(save_work, save_later);

void cfg_unlock(void)
{
	save();
	k_mutex_unlock(&cfg_mutex);
	atomic_set(&changed, 1);
}

void cfg_unlock_save_later(void)
{
	k_mutex_unlock(&cfg_mutex);
	k_work_reschedule(&save_work, SAVE_DELAY);
	atomic_set(&changed, 1);
}

bool cfg_take_changed(void)
{
	return atomic_cas(&changed, 1, 0);
}
