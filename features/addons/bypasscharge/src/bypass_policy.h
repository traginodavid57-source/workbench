/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef LUMINAIRE_BYPASS_POLICY_H
#define LUMINAIRE_BYPASS_POLICY_H

/* The caller supplies bool (linux/types.h or stdbool.h). */
static inline bool bypass_wants_inhibit(unsigned int mode, unsigned int limit,
					bool owned, int capacity,
					bool healthy, bool supplied)
{
	if (!healthy || !supplied || capacity < 0 || capacity > 100)
		return false;

	/* Leave charging alone at low state of charge. Hysteresis avoids chatter. */
	if (mode == 1)
		return capacity >= (owned ? 21 : 25);

	if (mode == 2 && limit >= 25 && limit <= 100)
		return owned ? capacity > (int)limit - 3 : capacity >= (int)limit;

	return false;
}

#endif
