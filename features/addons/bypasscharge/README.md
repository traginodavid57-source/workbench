# GKI Bypass Charge (experimental)

An opt-in, vendor-independent **charge-inhibit** controller for GKI 6.1, 6.6 and
6.12. It uses the battery driver's documented `CHARGE_BEHAVIOUR` property, not
instruction scanning or power-limit changes. Native support is detected at
runtime; hardware that does not expose it is not supported. Inhibit-charge is
not proof that the system is powered entirely by the charger.

## Build

Enable **GKI Bypass Charge (experimental)** in the Luminaire Builder workflow.
It is off by default. Selecting it excludes incompatible legacy device-specific
bypass patches on malachite and onyx. The legacy files remain unchanged.
Older GKI branches do not expose the required native API in Luminaire's sources.

## Runtime interface

Root-only parameters under `/sys/module/gki_bypass_charge/parameters/`:

| Parameter | Meaning |
| --- | --- |
| `probe` | Read-only: native-candidate, unsupported, battery-unavailable, not-ready |
| `status` | Controller state and last error; inhibit-active is driver read-back, not hardware verification |
| `battery_name` | Read-only at runtime; defaults to battery (boot parameter can select another battery) |
| `mode` | 0 off, 1 manual, 2 automatic; rejected at boot until initialized |
| `limit` | Automatic threshold (25-100%, default 80%) |

A read-only diagnostic script, `tools/probe-device.sh`, lists relevant
properties and the platform/kernel. It does not change any sysfs settings.

The controller will not inhibit unless the battery reports valid capacity,
present and good health, an associated online supplier, and a writable and
readable native property initially in AUTO. It respects externally owned modes.
It restores its own change below the hysteresis threshold, on unplug, invalid
telemetry, suspend, shutdown, or explicit off. If restoration fails it disarms
and retries while ownership remains, and reports an error. Off is the default.
It never sets FORCE_DISCHARGE, input current/voltage limits, JEITA or thermal
votes, nor writes private vendor memory.

## Validation / limitations

Host policy tests exercise thresholds, invalid data and power/health gates.
The host mock also exercises native-property rejection/read-back, unplug,
external ownership, suspend, restore retries, and missing suppliers. The mock
does not model kernel concurrency, actual vendor drivers, or electrical behavior.
A successful kernel build is not hardware validation. Start with a read-only
probe; if it reports unsupported, collect driver source and power_supply
properties to design a documented backend. Do not infer support from the SoC
name. Neither Xiaomi's legacy MediaTek nor MCA private interfaces are reused by
this generic backend.

Linux ABI reference: https://docs.kernel.org/6.9/admin-guide/abi-testing.html
(`/sys/class/power_supply/<supply_name>/charge_behaviour`).
