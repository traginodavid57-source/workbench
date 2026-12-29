#!/system/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Read-only inspection. No charging, thermal, or voltage writes.
printf 'kernel: '
uname -r
for prop in ro.product.device ro.board.platform ro.soc.model; do
    printf '%s: ' "$prop"
    getprop "$prop"
done
for supply in /sys/class/power_supply/*; do
    [ -d "$supply" ] || continue
    printf '\n[%s]\n' "${supply##*/}"
    for property in type present online health status capacity charge_behaviour charge_types; do
        if [ -r "$supply/$property" ]; then
            printf '%s: ' "$property"
            cat "$supply/$property" 2>/dev/null || printf '(unreadable)\n'
        fi
    done
done
for property in probe status battery_name; do
    path="/sys/module/gki_bypass_charge/parameters/$property"
    if [ -r "$path" ]; then
        printf '\ngki_bypass_charge/%s: ' "$property"
        cat "$path"
    fi
done
