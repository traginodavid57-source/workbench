// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <stdbool.h>
#include "../src/bypass_policy.h"

int main(void)
{
	assert(!bypass_wants_inhibit(0, 80, false, 100, true, true));
	assert(!bypass_wants_inhibit(1, 80, false, 24, true, true));
	assert(bypass_wants_inhibit(1, 80, false, 25, true, true));
	assert(bypass_wants_inhibit(1, 80, true, 21, true, true));
	assert(!bypass_wants_inhibit(1, 80, true, 20, true, true));
	assert(!bypass_wants_inhibit(2, 80, false, 79, true, true));
	assert(bypass_wants_inhibit(2, 80, false, 80, true, true));
	assert(bypass_wants_inhibit(2, 80, true, 78, true, true));
	assert(!bypass_wants_inhibit(2, 80, true, 77, true, true));
	assert(!bypass_wants_inhibit(2, 25, true, 22, true, true));
	assert(!bypass_wants_inhibit(2, 24, true, 100, true, true));
	assert(!bypass_wants_inhibit(2, 101, true, 100, true, true));
	assert(!bypass_wants_inhibit(1, 80, true, -1, true, true));
	assert(!bypass_wants_inhibit(1, 80, true, 101, true, true));
	assert(!bypass_wants_inhibit(1, 80, true, 80, false, true));
	assert(!bypass_wants_inhibit(1, 80, true, 80, true, false));
	assert(!bypass_wants_inhibit(3, 80, true, 80, true, true));
	return 0;
}
