# SPDX-License-Identifier: GPL-3.0-or-later
from __future__ import annotations

import re
import shutil
from pathlib import Path

from luminaire.context import BuildContext
from luminaire.patch import gki_defconfig_enable
from luminaire.proc import fail, ok

KCONFIG = """config GKI_BYPASS_CHARGE
	bool "GKI native charge-inhibit controller (experimental)"
	depends on POWER_SUPPLY && SYSFS
	default n
	help
	  Opt-in control of a battery driver's native CHARGE_BEHAVIOUR property.
	  No action at boot. Does not modify charger voltage, thermal protection,
	  or private vendor structures.
"""
MAKEFILE = "obj-$(CONFIG_GKI_BYPASS_CHARGE) += gki_bypass_charge.o"


def apply(ctx: BuildContext, feature_dir: Path) -> bool:
    supply = ctx.kernel_src / "drivers" / "power" / "supply"
    header = ctx.kernel_src / "include" / "linux" / "power_supply.h"
    if not header.is_file():
        fail("GKI bypass: power_supply header missing")
    text = header.read_text(encoding="utf-8")
    for symbol in (
        "POWER_SUPPLY_PROP_CHARGE_BEHAVIOUR",
        "POWER_SUPPLY_CHARGE_BEHAVIOUR_INHIBIT_CHARGE",
        "POWER_SUPPLY_CHARGE_BEHAVIOUR_AUTO",
        "power_supply_am_i_supplied",
        "power_supply_property_is_writeable",
    ):
        if not re.search(rf"\b{symbol}\b", text):
            fail(f"GKI bypass: native API missing: {symbol}; no unsafe fallback")

    kconfig = supply / "Kconfig"
    makefile = supply / "Makefile"
    if not kconfig.is_file() or not makefile.is_file():
        fail("GKI bypass: power_supply build files missing")
    config_text = kconfig.read_text(encoding="utf-8")
    make_text = makefile.read_text(encoding="utf-8")
    if "config GKI_BYPASS_CHARGE\n" in config_text and KCONFIG not in config_text:
        fail("GKI bypass: conflicting Kconfig definition")
    for name in ("gki_bypass_charge.c", "bypass_policy.h"):
        src = feature_dir / "src" / name
        dst = supply / name
        if dst.exists() and dst.read_bytes() != src.read_bytes():
            fail(f"GKI bypass: refusing to overwrite unrelated {dst}")
    if KCONFIG not in config_text:
        kconfig.write_text(config_text.rstrip() + "\n\n" + KCONFIG, encoding="utf-8")
    if MAKEFILE not in make_text:
        makefile.write_text(make_text.rstrip() + "\n\n" + MAKEFILE + "\n", encoding="utf-8")
    for name in ("gki_bypass_charge.c", "bypass_policy.h"):
        shutil.copyfile(feature_dir / "src" / name, supply / name)
    gki_defconfig_enable(ctx, "CONFIG_POWER_SUPPLY", "CONFIG_GKI_BYPASS_CHARGE")
    ok("GKI bypass: native charge-inhibit controller integrated (runtime off)")
    return True
