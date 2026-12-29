// SPDX-License-Identifier: GPL-2.0-only
/*
 * GKI charge-inhibit controller. A vendor power_supply driver must implement
 * CHARGE_BEHAVIOUR; the driver remains responsible for every hardware limit.
 * This deliberately does not infer private offsets or modify vendor code.
 */
#define pr_fmt(fmt) "gki_bypass_charge: " fmt

#include <linux/device.h>
#include <linux/errno.h>
#include <linux/init.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/kstrtox.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/notifier.h>
#include <linux/power_supply.h>
#include <linux/reboot.h>
#include <linux/suspend.h>
#include <linux/types.h>
#include <linux/workqueue.h>

#include "bypass_policy.h"

#define POLL_INTERVAL (10 * HZ)

static DEFINE_MUTEX(bypass_lock);
static unsigned int mode;
static unsigned int limit = 80;
static char battery_name[64] = "battery";
static bool ready, paused;
/* A device reference identifies the exact supply on which we changed policy.
 * It is not a retained power_supply reference or a vendor drvdata pointer.
 */
static struct device *owner;
static const char *state = "disabled";
static int last_error;

static void bypass_work(struct work_struct *work);
static DECLARE_DELAYED_WORK(bypass_dwork, bypass_work);

module_param_string(battery_name, battery_name, sizeof(battery_name), 0400);
MODULE_PARM_DESC(battery_name, "Battery power_supply name (boot-time only)");

static void set_state(const char *new_state, int error)
{
	state = new_state;
	last_error = error;
}

static int read_int(struct power_supply *psy, enum power_supply_property prop,
		    int *value)
{
	union power_supply_propval val;
	int ret = power_supply_get_property(psy, prop, &val);

	if (!ret)
		*value = val.intval;
	return ret;
}

static bool has_behaviour(struct power_supply *psy)
{
	size_t i;

	if (psy->desc->type != POWER_SUPPLY_TYPE_BATTERY)
		return false;
	for (i = 0; i < psy->desc->num_properties; i++)
		if (psy->desc->properties[i] == POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR)
			return power_supply_property_is_writeable(psy,
					POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR) > 0;
	return false;
}

static int set_behaviour(struct power_supply *psy, int behaviour)
{
	union power_supply_propval val = { .intval = behaviour };

	return power_supply_set_property(psy, POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR,
					 &val);
}

static void drop_owner(void)
{
	if (owner)
		put_device(owner);
	owner = NULL;
}

/* Caller holds bypass_lock. Never reset another controller's policy.
 * If a driver rejects restoration, keep ownership and retry; don't claim
 * that bypass is off until a read-back confirms that it is no longer ours.
 */
static int restore_charge(struct power_supply *psy)
{
	int current, ret;

	if (!owner)
		return 0;
	if (!psy || owner != &psy->dev) {
		drop_owner();
		mode = 0;
		set_state("supply-lost", -ENODEV);
		return -ENODEV;
	}

	ret = read_int(psy, POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR, &current);
	if (ret)
		goto failed;
	if (current != POWER_SUPPLY_CHARGE_BEHAVIOUR_INHIBIT_CHARGE) {
		drop_owner();
		return 0;
	}
	ret = set_behaviour(psy, POWER_SUPPLY_CHARGE_BEHAVIOUR_AUTO);
	if (ret)
		goto failed;
	ret = read_int(psy, POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR, &current);
	if (ret)
		goto failed;
	if (current == POWER_SUPPLY_CHARGE_BEHAVIOUR_INHIBIT_CHARGE) {
		ret = -EIO;
		goto failed;
	}
	drop_owner();
	return 0;

failed:
	mode = 0;
	set_state("restore-failed", ret);
	return ret;
}

static int restore_current_supply(void)
{
	struct power_supply *psy;
	int ret;

	if (!owner)
		return 0;
	psy = power_supply_get_by_name(battery_name);
	ret = restore_charge(psy);
	if (psy)
		power_supply_put(psy);
	return ret;
}

/* No vendor-specific current/voltage setters; only the native inhibit mode. */
static void update_charge(void)
{
	struct power_supply *psy;
	int current, capacity, health, present, supplied, ret;
	bool healthy, want;

	if (!mode) {
		if (!restore_current_supply())
			set_state("disabled", 0);
		return;
	}

	psy = power_supply_get_by_name(battery_name);
	if (!psy || (owner && owner != &psy->dev)) {
		if (owner)
			restore_charge(psy);
		else
			set_state("battery-unavailable", -ENODEV);
		goto out;
	}
	if (!has_behaviour(psy)) {
		if (!restore_charge(psy))
			set_state("unsupported", -EOPNOTSUPP);
		goto out;
	}

	ret = read_int(psy, POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR, &current);
	if (ret) {
		if (!restore_charge(psy))
			set_state("read-failed", ret);
		goto out;
	}

	/* A competing controller changed the property: yield, don't fight it. */
	if (owner && current != POWER_SUPPLY_CHARGE_BEHAVIOUR_INHIBIT_CHARGE) {
		drop_owner();
		mode = 0;
		set_state("external-control", 0);
		goto out;
	}
	if (!owner && current != POWER_SUPPLY_CHARGE_BEHAVIOUR_AUTO) {
		mode = 0;
		set_state("external-control", 0);
		goto out;
	}

	supplied = power_supply_am_i_supplied(psy);
	ret = read_int(psy, POWER_SUPPLY_PROP_PRESENT, &present);
	ret = ret ?: read_int(psy, POWER_SUPPLY_PROP_HEALTH, &health);
	ret = ret ?: read_int(psy, POWER_SUPPLY_PROP_CAPACITY, &capacity);
	healthy = !ret && present == 1 && health == POWER_SUPPLY_HEALTH_GOOD;
	want = bypass_wants_inhibit(mode, limit, !!owner,
				    ret ? -1 : capacity, healthy, supplied > 0);
	if (!want) {
		if (!restore_charge(psy)) {
			if (ret || supplied < 0)
				set_state("telemetry-unavailable", ret ?: supplied);
			else if (!healthy)
				set_state("battery-not-ready", -EAGAIN);
			else
				set_state(supplied == 0 ? "waiting-power" : "waiting-capacity", 0);
		}
		goto out;
	}

	if (!owner) {
		ret = set_behaviour(psy, POWER_SUPPLY_CHARGE_BEHAVIOUR_INHIBIT_CHARGE);
		if (ret) {
			mode = 0;
			set_state("rejected-by-driver", ret);
			goto out;
		}
		owner = get_device(&psy->dev);
		ret = read_int(psy, POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR, &current);
		if (ret || current != POWER_SUPPLY_CHARGE_BEHAVIOUR_INHIBIT_CHARGE) {
			mode = 0;
			if (!restore_charge(psy))
				set_state("not-confirmed", ret ?: -EIO);
			goto out;
		}
	}
	set_state("inhibit-active", 0);
out:
	if (psy)
		power_supply_put(psy);
}

static void bypass_work(struct work_struct *work)
{
	mutex_lock(&bypass_lock);
	if (!paused)
		update_charge();
	if (!paused && (mode || owner))
		queue_delayed_work(system_power_efficient_wq, &bypass_dwork, POLL_INTERVAL);
	mutex_unlock(&bypass_lock);
}

static int set_control(const char *val, const struct kernel_param *kp)
{
	unsigned int value;
	int ret = kstrtouint(val, 0, &value);
	bool is_mode = kp->arg == &mode;

	if (ret)
		return ret;
	if (is_mode ? value > 2 : (value < 25 || value > 100))
		return -EINVAL;
	if (!READ_ONCE(ready))
		return -EBUSY;

	mutex_lock(&bypass_lock);
	/* No activation from the kernel command line or during shutdown/sleep. */
	if (is_mode && value && (!ready || paused || (owner && !mode))) {
		ret = -EBUSY;
		goto out;
	}
	if (is_mode && !value) {
		mode = 0;
		ret = restore_current_supply();
		if (!ret)
			set_state("disabled", 0);
	} else {
		*(unsigned int *)kp->arg = value;
	}
	if (ready && !paused && (mode || owner))
		mod_delayed_work(system_power_efficient_wq, &bypass_dwork, 0);
out:
	mutex_unlock(&bypass_lock);
	return ret;
}

static int get_control(char *buf, const struct kernel_param *kp)
{
	int ret;

	mutex_lock(&bypass_lock);
	ret = scnprintf(buf, PAGE_SIZE, "%u", *(unsigned int *)kp->arg);
	mutex_unlock(&bypass_lock);
	return ret;
}

static const struct kernel_param_ops control_ops = {
	.set = set_control,
	.get = get_control,
};
module_param_cb(mode, &control_ops, &mode, 0600);
module_param_cb(limit, &control_ops, &limit, 0600);
MODULE_PARM_DESC(mode, "0=off, 1=manual, 2=automatic; off at boot");
MODULE_PARM_DESC(limit, "Automatic threshold (25-100 percent, default 80)");

static int get_status(char *buf, const struct kernel_param *kp)
{
	int ret;

	mutex_lock(&bypass_lock);
	ret = scnprintf(buf, PAGE_SIZE, "%s error=%d", state, last_error);
	mutex_unlock(&bypass_lock);
	return ret;
}

static int get_probe(char *buf, const struct kernel_param *kp)
{
	struct power_supply *psy;
	int current, ret;
	const char *result = "battery-unavailable";

	/* Read-only probe, including when mode is off. */
	mutex_lock(&bypass_lock);
	if (!ready) {
		result = "not-ready";
		goto done;
	}
	psy = power_supply_get_by_name(battery_name);
	if (psy) {
		result = "unsupported";
		if (has_behaviour(psy) &&
		    !read_int(psy, POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR, &current))
			result = "native-candidate";
		power_supply_put(psy);
	}
done:
	ret = scnprintf(buf, PAGE_SIZE, "%s", result);
	mutex_unlock(&bypass_lock);
	return ret;
}

static const struct kernel_param_ops status_ops = { .get = get_status };
static const struct kernel_param_ops probe_ops = { .get = get_probe };
module_param_cb(status, &status_ops, NULL, 0400);
module_param_cb(probe, &probe_ops, NULL, 0400);

static int bypass_pm_event(struct notifier_block *nb, unsigned long event, void *data)
{
	int ret = 0;

	mutex_lock(&bypass_lock);
	switch (event) {
	case PM_SUSPEND_PREPARE:
	case PM_HIBERNATION_PREPARE:
	case PM_RESTORE_PREPARE:
		paused = true;
		ret = restore_current_supply();
		if (ret) {
			paused = false;
			if (owner)
				mod_delayed_work(system_power_efficient_wq, &bypass_dwork, 0);
		} else
			set_state(mode ? "suspended" : "disabled", 0);
		break;
	case PM_POST_SUSPEND:
	case PM_POST_HIBERNATION:
	case PM_POST_RESTORE:
		paused = false;
		if (mode || owner)
			mod_delayed_work(system_power_efficient_wq, &bypass_dwork, 0);
		break;
	}
	mutex_unlock(&bypass_lock);
	return notifier_from_errno(ret);
}

static struct notifier_block bypass_pm_nb = { .notifier_call = bypass_pm_event };

static int bypass_reboot_event(struct notifier_block *nb, unsigned long event, void *data)
{
	mutex_lock(&bypass_lock);
	paused = true;
	mode = 0;
	if (restore_current_supply())
		pr_warn("could not restore native charging before reboot\n");
	mutex_unlock(&bypass_lock);
	return NOTIFY_DONE;
}

static struct notifier_block bypass_reboot_nb = { .notifier_call = bypass_reboot_event };

static int __init gki_bypass_init(void)
{
	int ret = register_pm_notifier(&bypass_pm_nb);

	if (ret)
		return ret;
	ret = register_reboot_notifier(&bypass_reboot_nb);
	if (ret) {
		unregister_pm_notifier(&bypass_pm_nb);
		return ret;
	}
	mutex_lock(&bypass_lock);
	ready = true;
	mutex_unlock(&bypass_lock);
	return 0;
}
late_initcall(gki_bypass_init);
