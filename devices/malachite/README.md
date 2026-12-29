# Redmi (`malachite`)

Device profile for `malachite` (MT6878, android14-6.1) with built-in bypass charge.

Control (off by default):

- `/sys/module/mtk_bypass/parameters/mode`: `0` off, `1` on, `2` auto
- `/sys/module/mtk_bypass/parameters/limit`: percentage for auto mode (20-100, default 80)

## Source & Credits

- **Maintainer:** traginodavid57-source
- **Source:** `devices/malachite/device.json`
