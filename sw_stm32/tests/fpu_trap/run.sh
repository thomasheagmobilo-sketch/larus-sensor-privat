#!/bin/sh
# Needs arm-none-eabi-gcc, qemu-system-arm and the firmware built by scripts/ci_build.py
set -e
here=$(cd "$(dirname "$0")" && pwd); root=$here/../..
object=$root/Release-ci/Core/Src/emergency.c.o
if ! command -v qemu-system-arm >/dev/null || [ ! -f "$object" ]; then echo "skipped"; exit 77; fi
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
# emergency.c overrides these C library functions, the test needs the originals
arm-none-eabi-objcopy --redefine-sym _read=fw_read --redefine-sym abort=fw_abort "$object" "$tmp/emergency.o"
for name in fpu_trap_test fpu_nested_tick_test; do
  arm-none-eabi-gcc -mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -O1 --specs=rdimon.specs \
    -T "$root/lib/tests/target/mps2_an386.ld" -Wl,--no-warn-rwx-segments \
    "$here/$name.c" "$tmp/emergency.o" -o "$tmp/$name.elf"
done
qemu="timeout 120 qemu-system-arm -M mps2-an386 -nographic -semihosting-config enable=on,target=native"
$qemu -kernel "$tmp/fpu_trap_test.elf"
$qemu -icount shift=6 -kernel "$tmp/fpu_nested_tick_test.elf"
