/* Host tests for the table of Bluetooth devices: slots that stay put, names, and addresses that change. */
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "host_table.h"

static struct host host(uint8_t id, bool paired, int link, const char *name)
{
	struct host h = {.addr = {1, id}, .used = true, .paired = paired, .connected = link >= 0};

	h.link = link < 0 ? 0 : link;
	strcpy(h.name, name);
	return h;
}

static int slot_of(const struct host_table *t, uint8_t id)
{
	for (int s = 0; s < HOST_SLOTS; s++) {
		if (t->slots[s].used && t->slots[s].addr[1] == id) {
			return s;
		}
	}
	return -1;
}

static void test_slots_stay(void)
{
	struct host_table t = {0};
	struct host three[] = {host(1, true, -1, "A"), host(2, true, 0, "B"), host(3, true, -1, "C")};
	struct host two[] = {host(3, true, 1, ""), host(1, true, -1, "")};

	CHECK(host_table_update(&t, three, 3) == 7, "three new");
	CHECK(host_table_update(&t, three, 3) == 0, "nothing changed");
	CHECK(host_table_update(&t, two, 2) == 6, "one gone, one connected");
	CHECK(slot_of(&t, 1) == 0 && slot_of(&t, 3) == 2 && slot_of(&t, 2) < 0, "slots stay");
	CHECK(strcmp(t.slots[0].name, "A") == 0 && strcmp(t.slots[2].name, "C") == 0, "names stay");
	three[1] = host(4, false, 0, "");
	CHECK(host_table_update(&t, three, 3) && slot_of(&t, 4) == 1 && t.slots[1].name[0] == 0,
	      "a new device in a freed slot has no old name");
}

static void test_pairing_changes_address(void)
{
	struct host_table t = {0};
	struct host before[] = {host(9, false, 0, "Mac"), host(5, true, 1, "Pad")};
	struct host after[] = {host(1, true, 0, ""), host(5, true, 1, "")};

	host_table_update(&t, before, 2);
	CHECK(host_table_update(&t, after, 2) == 1, "only that slot changed");
	CHECK(slot_of(&t, 1) == 0 && strcmp(t.slots[0].name, "Mac") == 0, "same connection, same slot and name");

	/* A device known from before connects under a temporary address first. */
	struct host again[] = {host(1, true, -1, ""), host(8, false, 0, "")};
	struct host resolved[] = {host(1, true, 0, "")};

	host_table_update(&t, again, 2);
	CHECK(slot_of(&t, 8) >= 0 && slot_of(&t, 1) == 0, "two entries for now");
	host_table_update(&t, resolved, 1);
	CHECK(slot_of(&t, 1) == 0 && slot_of(&t, 8) < 0 && t.slots[0].connected, "back to its own slot");
}

static void test_tag(void)
{
	struct host a = host(1, true, -1, "x"), b = host(2, true, -1, "x"), c = host(1, false, 1, "y");

	CHECK(host_tag(&a) != host_tag(&b), "different devices");
	CHECK(host_tag(&a) == host_tag(&c), "same device in another state");
	CHECK(host_tag(&a) < 1 << 14, "14 bits");
}

/* Random devices coming and going: everyone listed once, unchanged slots not reported, no slot moves. */
static void test_random(void)
{
	struct host_table t = {0};

	for (int round = 0; round < 50000; round++) {
		struct host now[HOST_SLOTS];
		struct host_table old = t;
		int count = 0;

		for (int id = 1; id <= 20 && count < HOST_SLOTS; id++) {
			if (rand() % 3 == 0) {
				now[count++] = host(id, rand() % 2, -1, rand() % 2 ? "n" : "");
			}
		}
		for (int link = 0; link < 2 && link < count; link++) {
			if (rand() % 2) {
				now[link].connected = true;
				now[link].link = link;
			}
		}

		uint32_t changed = host_table_update(&t, now, count);
		int used = 0;

		for (int s = 0; s < HOST_SLOTS; s++) {
			used += t.slots[s].used;
			CHECK((changed >> s & 1) || memcmp(&old.slots[s], &t.slots[s], sizeof(old.slots[s])) == 0,
			      "unreported change");
		}
		CHECK(used == count, "%d devices, %d slots", count, used);
		for (int i = 0; i < count; i++) {
			int s = slot_of(&t, now[i].addr[1]), was = slot_of(&old, now[i].addr[1]);

			CHECK(s >= 0 && t.slots[s].paired == now[i].paired && t.slots[s].connected == now[i].connected,
			      "listed as it is");
			CHECK(was < 0 || was == s, "slot moved");
		}
	}
}

int main(void)
{
	srand(1);
	test_slots_stay();
	test_pairing_changes_address();
	test_tag();
	test_random();
	return report();
}
