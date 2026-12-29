// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include "mock_kernel.h"
#include "../src/gki_bypass_charge.c"

static const enum power_supply_property props[] = {
	POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR, POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_HEALTH, POWER_SUPPLY_PROP_CAPACITY,
};
static struct power_supply_desc desc = {
	.type = POWER_SUPPLY_TYPE_BATTERY,
	.properties = props,
	.num_properties = sizeof(props) / sizeof(props[0]),
};
static struct power_supply battery = { .desc = &desc };
static bool available = true, writable = true, reject_write, ignore_write;
static int native_mode, capacity = 80, present = 1, health = POWER_SUPPLY_HEALTH_GOOD;
static int online = 1, writes, refs;

struct power_supply *power_supply_get_by_name(const char *name)
{
	if (!available || strcmp(name, "battery"))
		return NULL;
	refs++;
	return &battery;
}
void power_supply_put(struct power_supply *psy) { assert(psy == &battery); refs--; }
int power_supply_get_property(struct power_supply *psy, enum power_supply_property p,
			      union power_supply_propval *v)
{
	assert(psy == &battery);
	switch (p) {
	case POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR: v->intval = native_mode; break;
	case POWER_SUPPLY_PROP_PRESENT: v->intval = present; break;
	case POWER_SUPPLY_PROP_HEALTH: v->intval = health; break;
	case POWER_SUPPLY_PROP_CAPACITY: v->intval = capacity; break;
	default: return -EINVAL;
	}
	return 0;
}
int power_supply_set_property(struct power_supply *psy, enum power_supply_property p,
			      const union power_supply_propval *v)
{
	assert(psy == &battery && p == POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR);
	assert(v->intval == POWER_SUPPLY_CHARGE_BEHAVIOUR_AUTO ||
	       v->intval == POWER_SUPPLY_CHARGE_BEHAVIOUR_INHIBIT_CHARGE);
	writes++;
	if (reject_write) return -EIO;
	if (!ignore_write) native_mode = v->intval;
	return 0;
}
int power_supply_property_is_writeable(struct power_supply *psy, enum power_supply_property p)
{
	return writable;
}
int power_supply_am_i_supplied(struct power_supply *psy) { return online; }

static void arm(const char *value)
{
	struct kernel_param kp = { .arg = &mode };
	assert(!set_control(value, &kp));
	bypass_work(NULL);
}

int main(void)
{
	struct kernel_param kp = { .arg = &mode };
	char buf[PAGE_SIZE];

	assert(set_control("1", &kp) == -EBUSY);
	assert(!gki_bypass_init());
	assert(!writes && !mode);
	get_probe(buf, NULL);
	assert(!strcmp(buf, "native-candidate") && !writes);
	writable = false;
	arm("1");
	assert(!writes && !owner && !strcmp(state, "unsupported"));
	arm("0");
	writable = true;
	online = -ENODEV;
	arm("1");
	assert(!writes && !owner);
	online = 1;
	health = 0;
	bypass_work(NULL);
	assert(!writes);
	health = POWER_SUPPLY_HEALTH_GOOD;
	bypass_work(NULL);
	assert(writes == 1 && owner && native_mode == 1 && battery.dev.refs == 1);
	bypass_work(NULL);
	assert(writes == 1); /* no repeated charger writes */
	online = 0;
	bypass_work(NULL);
	assert(writes == 2 && !owner && !native_mode && !battery.dev.refs);
	online = 1;
	bypass_work(NULL);
	assert(owner && native_mode == 1);
	capacity = 20;
	bypass_work(NULL);
	assert(!owner && !native_mode);
	capacity = 80;
	bypass_work(NULL);
	assert(owner);
	assert(!bypass_pm_event(NULL, PM_SUSPEND_PREPARE, NULL));
	assert(paused && !owner && !native_mode);
	assert(!bypass_pm_event(NULL, PM_POST_SUSPEND, NULL));
	bypass_work(NULL);
	assert(owner && native_mode == 1);
	native_mode = POWER_SUPPLY_CHARGE_BEHAVIOUR_FORCE_DISCHARGE;
	bypass_work(NULL);
	assert(!owner && !mode && native_mode == 2 && !strcmp(state, "external-control"));
	arm("1");
	assert(!owner && !mode && native_mode == 2);
	native_mode = 0;
	reject_write = true;
	arm("1");
	assert(!owner && !mode && !strcmp(state, "rejected-by-driver"));
	reject_write = false;
	ignore_write = true;
	arm("1");
	assert(!owner && !mode && !strcmp(state, "not-confirmed"));
	ignore_write = false;
	arm("2");
	assert(owner && mode == 2);
	capacity = 77;
	bypass_work(NULL);
	assert(!owner && !native_mode);
	capacity = 80;
	bypass_work(NULL);
	assert(owner);
	reject_write = true;
	assert(set_control("0", &kp) == -EIO && owner && !mode);
	assert(set_control("1", &kp) == -EBUSY);
	reject_write = false;
	bypass_work(NULL);
	assert(!native_mode && !owner && !mode);
	arm("1");
	assert(owner);
	available = false;
	bypass_work(NULL);
	assert(!owner && !mode && !strcmp(state, "supply-lost"));
	assert(!refs && !battery.dev.refs);
	get_status(buf, NULL);
	assert(strstr(buf, "supply-lost"));
	return 0;
}
