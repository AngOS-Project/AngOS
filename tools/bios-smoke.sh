#!/bin/sh
set -eu

image=${1:-build/AngOS-bios-smoke.img}
command -v qemu-system-i386 >/dev/null 2>&1
command -v timeout >/dev/null 2>&1

if [ ! -f "$image" ]; then
    echo "BIOS smoke-test disk image not found: $image" >&2
    exit 2
fi

root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT HUP INT TERM

status=0
timeout 8s qemu-system-i386 \
    -machine pc \
    -m 32M \
    -display none \
    -monitor none \
    -serial none \
    -debugcon "file:$root/debugcon.log" \
    -global isa-debugcon.iobase=0xe9 \
    -drive "file=$image,format=raw,if=ide,index=0" \
    -boot order=c \
    -no-reboot \
    -no-shutdown || status=$?

if [ "$status" -ne 0 ] && [ "$status" -ne 124 ]; then
    cat "$root/debugcon.log" 2>/dev/null || true
    echo "BIOS smoke test QEMU exited unexpectedly with status $status." >&2
    exit "$status"
fi

if ! grep -q 'ANGOS_BIOS_E820_PASS' "$root/debugcon.log" ||
   ! grep -q 'ANGOS_BIOS_STAGE2_PASS' "$root/debugcon.log"; then
    cat "$root/debugcon.log" 2>/dev/null || true
    echo "BIOS smoke test did not collect a usable E820 map in stage two." >&2
    exit 1
fi

echo "x86-16 BIOS stage-two and E820 smoke test passed."
