#!/bin/sh
set -eu

image=\${1:-build/AngOS-bios.img}
command -v qemu-system-x86_64 >/dev/null 2>&1
command -v timeout >/dev/null 2>&1

if [ ! -f "$image" ]; then
    echo "BIOS kernel-test disk image not found: $image" >&2
    exit 2
fi

root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT HUP INT TERM

status=0
timeout 20s qemu-system-x86_64 \
    -machine pc \
    -m 256M \
    -display none \
    -monitor none \
    -serial "file:$root/serial.log" \
    -debugcon "file:$root/debugcon.log" \
    -global isa-debugcon.iobase=0xe9 \
    -drive "file=$image,format=raw,if=ide,index=0" \
    -boot order=c \
    -no-reboot \
    -no-shutdown || status=$?

if [ "$status" -ne 0 ] && [ "$status" -ne 124 ]; then
    cat "$root/debugcon.log" 2>/dev/null || true
    cat "$root/serial.log" 2>/dev/null || true
    echo "BIOS kernel smoke test QEMU exited unexpectedly with status $status." >&2
    exit "$status"
fi

for marker in \
    ANGOS_BIOS_ELF_LOAD_PASS \
    ANGOS_BIOS_TSBP_PASS \
    ANGOS_BIOS_PAGING_READY
do
    if ! grep -q "$marker" "$root/debugcon.log"; then
        cat "$root/debugcon.log" 2>/dev/null || true
        cat "$root/serial.log" 2>/dev/null || true
        echo "BIOS loader did not reach $marker." >&2
        exit 1
    fi
done

for marker in \
    "Boot: kernel init entered." \
    "Boot checkpoint: physical memory initialized." \
    "Boot checkpoint: paging and heap initialized." \
    "Boot checkpoint: timer initialized."
do
    if ! grep -q "$marker" "$root/serial.log"; then
        cat "$root/debugcon.log" 2>/dev/null || true
        cat "$root/serial.log" 2>/dev/null || true
        echo "BIOS boot did not reach kernel milestone: $marker" >&2
        exit 1
    fi
done

echo "Legacy BIOS loaded AngOS ELF64, completed the TSBP handoff, and booted the x86-64 kernel."
