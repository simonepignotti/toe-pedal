#include "host_table.h"

#include <string.h>

uint16_t host_tag(const struct host *h)
{
	uint32_t hash = 2166136261u; /* FNV-1a */

	for (unsigned int i = 0; i < sizeof(h->addr); i++) {
		hash = (hash ^ h->addr[i]) * 16777619u;
	}
	return (hash ^ hash >> 14 ^ hash >> 28) & 0x3fff;
}

static bool same_addr(const struct host *a, const struct host *b)
{
	return memcmp(a->addr, b->addr, sizeof(a->addr)) == 0;
}

static const struct host *find_addr(const struct host *list, int count, const struct host *h)
{
	for (int i = 0; i < count; i++) {
		if (list[i].used && same_addr(&list[i], h)) {
			return &list[i];
		}
	}
	return NULL;
}

static const struct host *find_link(const struct host *list, int count, const struct host *h)
{
	for (int i = 0; h->connected && i < count; i++) {
		if (list[i].used && list[i].connected && list[i].link == h->link) {
			return &list[i];
		}
	}
	return NULL;
}

static bool differs(const struct host *a, const struct host *b)
{
	return a->used != b->used || !same_addr(a, b) || a->paired != b->paired || a->connected != b->connected ||
	       (a->connected && a->link != b->link) || strcmp(a->name, b->name) != 0;
}

uint32_t host_table_update(struct host_table *t, const struct host *now, int count)
{
	struct host_table next = {0};
	uint32_t changed = 0;

	/* Known hosts keep their slot. */
	for (int s = 0; s < HOST_SLOTS; s++) {
		const struct host *old = &t->slots[s];
		const struct host *h = old->used ? find_addr(now, count, old) : NULL;

		if (!h && old->used) {
			/* The same connection under a new address, unless that address has a slot already. */
			h = find_link(now, count, old);
			if (h && find_addr(t->slots, HOST_SLOTS, h)) {
				h = NULL;
			}
		}
		if (h) {
			next.slots[s] = *h;
			if (h->name[0] == '\0') {
				memcpy(next.slots[s].name, old->name, HOST_NAME_MAX);
			}
		}
	}

	/* New ones get a free slot. */
	for (int i = 0; i < count; i++) {
		if (!now[i].used || find_addr(next.slots, HOST_SLOTS, &now[i])) {
			continue;
		}
		for (int s = 0; s < HOST_SLOTS; s++) {
			if (!next.slots[s].used) {
				next.slots[s] = now[i];
				break;
			}
		}
	}

	for (int s = 0; s < HOST_SLOTS; s++) {
		if (differs(&t->slots[s], &next.slots[s])) {
			changed |= 1u << s;
		}
	}
	*t = next;
	return changed;
}
