import subprocess
import sys
from pathlib import Path


def main():
    if len(sys.argv) != 5:
        raise SystemExit("usage: test_uefi_boot.py <disk-image> <qemu> <code-firmware> <vars-firmware>")

    image, qemu, code, vars_template = sys.argv[1:]
    image = Path(image).resolve()
    code = Path(code).resolve()
    vars_template = Path(vars_template).resolve()
    vars_copy = image.with_name("uefi-vars.fd")
    serial_log = image.with_name("uefi-serial.log")

    for path in (image, code, vars_template):
        if not path.is_file():
            raise SystemExit(f"required UEFI test input is missing: {path}")

    vars_copy.write_bytes(vars_template.read_bytes())
    serial_log.unlink(missing_ok=True)

    command = [
        qemu,
        "-machine", "q35",
        "-m", "512M",
        "-display", "none",
        "-monitor", "none",
        "-serial", f"file:{serial_log}",
        "-drive", f"if=pflash,format=raw,readonly=on,file={code}",
        "-drive", f"if=pflash,format=raw,file={vars_copy}",
        "-drive", f"format=raw,file={image}",
        "-boot", "order=c",
        "-no-reboot",
        "-no-shutdown",
    ]

    try:
        subprocess.run(
            command,
            check=False,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
            timeout=20,
        )
    except subprocess.TimeoutExpired:
        pass

    output = serial_log.read_text(encoding="ascii", errors="replace") if serial_log.exists() else ""
    required = [
        "Boot: kernel init entered.",
        "Boot checkpoint: physical memory initialized.",
        "Boot checkpoint: GDT initialized.",
        "Boot checkpoint: IDT initialized.",
        "Boot checkpoint: paging and heap initialized.",
        "Boot checkpoint: timer initialized.",
        "Boot checkpoint: timer interrupts verified.",
        "Boot checkpoint: kernel initialization complete.",
    ]
    missing = [marker for marker in required if marker not in output]
    if missing:
        for marker in missing:
            print(f"Missing UEFI kernel output: {marker}", file=sys.stderr)
        print(output, file=sys.stderr)
        raise SystemExit("UEFI QEMU boot test failed")

    if "ANGOS WATCHTOWER - KERNEL PANIC" in output:
        print(output, file=sys.stderr)
        raise SystemExit("UEFI kernel entered but panicked")

    print("UEFI QEMU kernel boot test passed")


if __name__ == "__main__":
    main()
