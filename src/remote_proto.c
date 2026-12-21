#include "remote_proto.h"

#include <math.h>
#include <string.h>

#define MSG_INFO 0x40
#define MSG_PARAM 0x41
#define MSG_STATUS 0x42
#define MSG_BATTERY 0x43
#define VALUE_MAX 0x3fff
#define ANGLE_OFFSET 8192

static const uint8_t prefix[] = {0x7d, 'T', 'P'};

bool remote_decode(const uint8_t *data, size_t len, struct remote_cmd *out)
{
	if (len < sizeof(prefix) + 1 || memcmp(data, prefix, sizeof(prefix)) != 0) {
		return false;
	}
	data += sizeof(prefix);
	len -= sizeof(prefix);

	*out = (struct remote_cmd){.type = data[0]};
	switch (data[0]) {
	case REMOTE_GET:
	case REMOTE_CALIBRATE:
	case REMOTE_WATCH:
	case REMOTE_FREEZE:
	case REMOTE_DEFAULTS:
		return len == 1;
	case REMOTE_SET:
		if (len != 4 || data[1] >= PARAM_COUNT) {
			return false;
		}
		out->param = data[1];
		out->value = data[2] << 7 | data[3];
		return true;
	default:
		return false;
	}
}

static uint8_t *start(uint8_t *buf, uint8_t msg)
{
	memcpy(buf, prefix, sizeof(prefix));
	buf[sizeof(prefix)] = msg;
	return buf + sizeof(prefix) + 1;
}

static uint8_t *put14(uint8_t *p, float v)
{
	long n = lroundf(v);

	n = n < 0 ? 0 : (n > VALUE_MAX ? VALUE_MAX : n);
	*p++ = n >> 7;
	*p++ = n & 0x7f;
	return p;
}

static uint8_t put7(int v)
{
	return v < 0 ? 0 : (v > 127 ? 127 : v);
}

size_t remote_encode_info(uint8_t *buf)
{
	uint8_t *p = start(buf, MSG_INFO);

	*p++ = REMOTE_PROTO_VERSION;
	return p - buf;
}

size_t remote_encode_param(uint8_t *buf, const struct pedal_cfg *cfg, enum pedal_param id)
{
	uint8_t *p = start(buf, MSG_PARAM);

	*p++ = id;
	p = put14(p, param_get(cfg, id));
	p = put14(p, param_ranges[id].min);
	p = put14(p, param_ranges[id].max);
	return p - buf;
}

size_t remote_encode_status(uint8_t *buf, const struct remote_status *st)
{
	uint8_t *p = start(buf, MSG_STATUS);

	*p++ = st->flags;
	*p++ = st->result;
	*p++ = put7(st->live);
	*p++ = put7(st->out);
	p = put14(p, st->angle_deg * 10.0f + ANGLE_OFFSET);
	p = put14(p, st->travel_deg * 10.0f);
	p = put14(p, fabsf(st->swivel_dps));
	return p - buf;
}

size_t remote_encode_battery(uint8_t *buf, const struct battery_gauge *g)
{
	uint8_t *p = start(buf, MSG_BATTERY);

	*p++ = g->state;
	*p++ = put7(g->percent);
	p = put14(p, g->mv);
	return p - buf;
}
