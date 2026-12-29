// SPDX-License-Identifier: GPL-2.0-only
/* Minimal host-only mock; does not model kernel scheduling or lifetime races. */
#ifndef MOCK_KERNEL_H
#define MOCK_KERNEL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#define PAGE_SIZE 4096
#define HZ 100
#define __init
#define pr_warn(...) ((void)0)
#define MODULE_PARM_DESC(...)
#define module_param_string(...)
#define module_param_cb(...)
#define late_initcall(...)
#define DEFINE_MUTEX(name) int name
#define mutex_lock(lock) ((void)(lock))
#define mutex_unlock(lock) ((void)(lock))
#define READ_ONCE(x) (x)
#define scnprintf snprintf
struct work_struct { int unused; };
struct delayed_work { int unused; };
#define DECLARE_DELAYED_WORK(name, fn) struct delayed_work name
#define system_power_efficient_wq 0
#define queue_delayed_work(wq, work, delay) ((void)(work), (void)(delay))
#define mod_delayed_work(wq, work, delay) ((void)(work), (void)(delay))
struct kernel_param { void *arg; };
struct kernel_param_ops {
	int (*set)(const char *, const struct kernel_param *);
	int (*get)(char *, const struct kernel_param *);
};
static inline int kstrtouint(const char *s, unsigned int base, unsigned int *out)
{
	char *end;
	unsigned long v = strtoul(s, &end, base);
	if (s == end || (*end && strcmp(end, "\n")) || v > UINT32_MAX)
		return -EINVAL;
	*out = (unsigned int)v;
	return 0;
}
struct device { int refs; };
static inline struct device *get_device(struct device *d) { d->refs++; return d; }
static inline void put_device(struct device *d) { d->refs--; }
enum power_supply_property {
	POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR,
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_HEALTH,
	POWER_SUPPLY_PROP_CAPACITY,
};
enum {
	POWER_SUPPLY_TYPE_BATTERY = 1,
	POWER_SUPPLY_HEALTH_GOOD = 1,
	POWER_SUPPLY_CHARGE_BEHAVIOUR_AUTO = 0,
	POWER_SUPPLY_CHARGE_BEHAVIOUR_INHIBIT_CHARGE = 1,
	POWER_SUPPLY_CHARGE_BEHAVIOUR_FORCE_DISCHARGE = 2,
};
struct power_supply_desc {
	int type;
	const enum power_supply_property *properties;
	size_t num_properties;
};
struct power_supply { struct device dev; const struct power_supply_desc *desc; };
union power_supply_propval { int intval; };
struct power_supply *power_supply_get_by_name(const char *name);
void power_supply_put(struct power_supply *psy);
int power_supply_get_property(struct power_supply *psy, enum power_supply_property p,
			      union power_supply_propval *v);
int power_supply_set_property(struct power_supply *psy, enum power_supply_property p,
			      const union power_supply_propval *v);
int power_supply_property_is_writeable(struct power_supply *psy, enum power_supply_property p);
int power_supply_am_i_supplied(struct power_supply *psy);
struct notifier_block { int (*notifier_call)(struct notifier_block *, unsigned long, void *); };
#define PM_SUSPEND_PREPARE 1
#define PM_HIBERNATION_PREPARE 2
#define PM_RESTORE_PREPARE 3
#define PM_POST_SUSPEND 4
#define PM_POST_HIBERNATION 5
#define PM_POST_RESTORE 6
#define NOTIFY_DONE 0
static inline int notifier_from_errno(int ret) { return ret; }
static inline int register_pm_notifier(struct notifier_block *nb) { return 0; }
static inline int unregister_pm_notifier(struct notifier_block *nb) { return 0; }
static inline int register_reboot_notifier(struct notifier_block *nb) { return 0; }
#endif
