import re
import subprocess
import sys
from pathlib import Path


def main():
    if len(sys.argv) != 3:
        raise SystemExit("usage: test_bios_boot.py <disk-image> <qemu-executable>")

    image = Path(sys.argv[1]).resolve()
    qemu = sys.argv[2]
    log = image.with_name("bios-debug.log")
    serial_log = image.with_name("bios-serial.log")

    if not image.is_file():
        raise SystemExit(f"BIOS disk image not found: {image}")

    log.unlink(missing_ok=True)
    serial_log.unlink(missing_ok=True)

    command = [
        qemu,
        "-drive", f"format=raw,file={image}",
        "-boot", "order=c",
        "-m", "512M",
        "-display", "none",
        "-monitor", "none",
        "-serial", f"file:{serial_log}",
        "-debugcon", f"file:{log}",
        "-global", "isa-debugcon.iobase=0xe9",
        "-no-reboot",
        "-no-shutdown",
    ]

    try:
        subprocess.run(
            command,
            check=False,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
            timeout=12,
        )
    except subprocess.TimeoutExpired:
        pass
    else:
        raise SystemExit("QEMU exited before the BIOS smoke-test timeout")

    output = log.read_text(encoding="ascii", errors="replace") if log.exists() else ""

    required = [
        "AngOS BIOS stage 2",
        "A20 gate enabled and verified.",
        "CPU supports PAE, MSR and long mode.",
        "VBE linear framebuffer enabled.",
        "FAT32 kernel ELF loaded.",
        "BIOS entered x86-64 long mode.",
        "ELF64 program headers validated.",
        "ELF64 loadable segments copied and zero-filled.",
    ]

    missing = [message for message in required if message not in output]
    if missing:
        for message in missing:
            print(f"Missing BIOS output: {message}", file=sys.stderr)
        print(output, file=sys.stderr)
        raise SystemExit("BIOS boot smoke test failed")

    serial_output = serial_log.read_text(encoding="ascii", errors="replace") if serial_log.exists() else ""
    kernel_required = [
        "Boot: kernel init entered.",
        "Boot checkpoint: physical memory initialized.",
        "Boot checkpoint: GDT initialized.",
        "Boot checkpoint: IDT initialized.",
        "Boot checkpoint: paging and heap initialized.",
        "Boot checkpoint: timer initialized.",
        "Boot checkpoint: timer interrupts verified.",
        "Boot checkpoint: kernel initialization complete.",
    ]
    missing_kernel = [message for message in kernel_required if message not in serial_output]
    if missing_kernel:
        for message in missing_kernel:
            print(f"Missing kernel output: {message}", file=sys.stderr)
        print(serial_output, file=sys.stderr)
        raise SystemExit("BIOS kernel-entry test failed")

    if "ANGOS WATCHTOWER - KERNEL PANIC" in serial_output:
        print(serial_output, file=sys.stderr)
        raise SystemExit("BIOS kernel entered but panicked")

    match = re.search(r"E820 entries: 0x([0-9A-F]{4})", output)
    if not match or int(match.group(1), 16) == 0:
        print(output, file=sys.stderr)
        raise SystemExit("BIOS E820 memory map was empty or missing")

    print("BIOS boot smoke test passed")


if __name__ == "__main__":
    main()
