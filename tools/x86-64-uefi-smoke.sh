#!/bin/sh
set -eu

if [ -z "${X64_OVMF_CODE:-}" ] || [ -z "${X64_OVMF_VARS:-}" ]; then
    echo "Set X64_OVMF_CODE and X64_OVMF_VARS to matching x86-64 OVMF firmware files." >&2
    exit 2
fi

if [ ! -f "$X64_OVMF_CODE" ] || [ ! -f "$X64_OVMF_VARS" ]; then
    echo "x86-64 OVMF firmware files were not found." >&2
    exit 2
fi

command -v qemu-system-x86_64 >/dev/null 2>&1
command -v timeout >/dev/null 2>&1

root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT HUP INT TERM
mkdir -p "$root/esp/EFI/BOOT"
cp build/AngOS.efi "$root/esp/EFI/BOOT/BOOTX64.EFI"
cp build/AngOS.elf "$root/esp/AngOS.elf"
cp "$X64_OVMF_VARS" "$root/vars.fd"

status=0
timeout 60s qemu-system-x86_64 \
    -machine q35 \
    -m 512M \
    -display none \
    -monitor none \
    -serial "file:$root/serial.log" \
    -no-reboot \
    -drive "if=pflash,format=raw,readonly=on,file=$X64_OVMF_CODE" \
    -drive "if=pflash,format=raw,file=$root/vars.fd" \
    -drive "format=raw,file=fat:rw:$root/esp" || status=$?

if [ "$status" -ne 0 ] && [ "$status" -ne 124 ]; then
    cat "$root/serial.log" 2>/dev/null || true
    exit "$status"
fi

if ! grep -q 'Boot checkpoint: kernel initialization complete.' "$root/serial.log" ||
   ! grep -q 'Runtime test: PIT timer interrupts passed.' "$root/serial.log" ||
   grep -q 'Runtime test: PIT timer interrupts failed.' "$root/serial.log"; then
    cat "$root/serial.log" 2>/dev/null || true
    echo "x86-64 UEFI kernel smoke test did not reach the expected boot and timer milestones." >&2
    exit 1
fi

echo "x86-64 UEFI kernel smoke test passed."
