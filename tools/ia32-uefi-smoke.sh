#!/bin/sh
set -eu

if [ -z "${IA32_OVMF_CODE:-}" ] || [ -z "${IA32_OVMF_VARS:-}" ]; then
    echo "Set IA32_OVMF_CODE and IA32_OVMF_VARS to matching 32-bit OVMF firmware files." >&2
    exit 2
fi

if [ ! -f "$IA32_OVMF_CODE" ] || [ ! -f "$IA32_OVMF_VARS" ]; then
    echo "IA-32 OVMF firmware files were not found." >&2
    exit 2
fi

command -v qemu-system-i386 >/dev/null 2>&1
command -v timeout >/dev/null 2>&1

root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT HUP INT TERM
mkdir -p "$root/esp/EFI/BOOT"
cp build/BOOTIA32.EFI "$root/esp/EFI/BOOT/BOOTIA32.EFI"
cp build/AngOS-IA32.elf "$root/esp/AngOS-IA32.elf"
cp "$IA32_OVMF_VARS" "$root/vars.fd"

status=0
timeout 30s qemu-system-i386 \
    -machine q35 \
    -m 256M \
    -display none \
    -monitor none \
    -serial "file:$root/serial.log" \
    -debugcon "file:$root/handoff.log" \
    -no-reboot \
    -d int,guest_errors,cpu_reset \
    -D "$root/qemu-debug.log" \
    -drive "if=pflash,format=raw,readonly=on,file=$IA32_OVMF_CODE" \
    -drive "if=pflash,format=raw,file=$root/vars.fd" \
    -drive "format=raw,file=fat:rw:$root/esp" || status=$?

if [ "$status" -ne 0 ] && [ "$status" -ne 124 ]; then
    cat "$root/serial.log" 2>/dev/null || true
    exit "$status"
fi

if ! grep -q 'ANGOS X86 FOUNDATION PASS' "$root/serial.log" ||
   ! grep -q 'ANGOS X86 PAGING PASS' "$root/serial.log" ||
   ! grep -q 'ANGOS X86 TIMER PASS' "$root/serial.log" ||
   grep -q 'ANGOS X86 .* FAIL' "$root/serial.log"; then
    cat "$root/serial.log" 2>/dev/null || true
    echo "IA-32 handoff boundary markers:" >&2
    cat "$root/handoff.log" 2>/dev/null || true
    echo >&2
    if [ -s "$root/qemu-debug.log" ]; then
        echo "First QEMU fault diagnostics:" >&2
        fault_line=$(grep -n -m 1 -E "check_exception|Triple fault|v=0[6-9a-f]|v=1[0-4]" "$root/qemu-debug.log" | cut -d: -f1 || true)
        if [ -n "$fault_line" ]; then
            start=$((fault_line > 10 ? fault_line - 10 : 1))
            end=$((fault_line + 45))
            sed -n "${start},${end}p" "$root/qemu-debug.log" >&2
        else
            echo "No synchronous CPU fault was recorded." >&2
        fi
        echo "Final QEMU diagnostics:" >&2
        tail -n 120 "$root/qemu-debug.log" >&2
    fi
    echo "IA-32 UEFI kernel smoke test did not reach the expected serial milestones." >&2
    exit 1
fi

echo "IA-32 UEFI kernel smoke test passed."
