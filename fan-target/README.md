# fan_target for 14.23
Holds the PS5's fan target at 80 C (stock is 91), re-applied every 2 s. By drakmor, https://github.com/drakmor/fan_target at 8eff9cf;
changes: SIGPIPE ignored, and the target comes from `fan=` in `/data/ps5heater/settings.conf` (Block Heater's menu), 80 without it. Needed because nexHEN 1.50 falls back to 91 when an app opens or closes (it thinks stock is 95).

    ~/ps5/toolchain/ps5cc -std=c11 -O2 -Wall -Wextra -Werror -DFANTARGET_TARGET_C=80 -o fan_target.elf main.c -lkernel_sys

Block Heater 1.1 brings it along and starts it; for games without Block Heater, start it after a jailbreak. Starting it again replaces the old copy.
