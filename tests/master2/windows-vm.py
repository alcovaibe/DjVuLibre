#!/usr/bin/env python3
"""Exercise offline QEMU profiles or install a guest from a local Windows ISO."""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import threading
import time

# Debian 13 firmware paths, relative to the QEMU installation's share directory.
# The machine versions stay fixed across host upgrades.
PROFILES = {
    # executable suffix, machine, RAM in MiB, UEFI template
    "x86": ("i386", "pc-i440fx-10.0", 2048, None),
    "x64": ("x86_64", "pc-q35-10.0", 4096, "OVMF/OVMF_{}_4M.fd"),
    "arm64": ("aarch64", "virt-10.0,gic-version=3", 4096, "AAVMF/AAVMF_{}.fd"),
}


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def drive(path, options):
    # QEMU's -drive parser escapes a literal comma by doubling it.
    return ["-drive", f"file={str(path).replace(',', ',,')},{options}"]


def command(args, state, media):
    target, machine, ram, firmware = PROFILES[args.arch]
    exe = shutil.which("qemu-system-" + target)
    require(exe, f"Missing qemu-system-{target}")
    if not args.smoke:
        displays = subprocess.check_output([exe, "-display", "help"], text=True)
        require("gtk" in displays.splitlines(), "Install QEMU's GTK display module")
    share = Path(exe).resolve().parents[1] / "share"
    cmd = [exe, "-no-user-config", "-nodefaults", "-nic", "none", "-monitor", "none",
           "-accel", "tcg", "-machine", machine, "-cpu", "max", "-smp", "2",
           "-m", str(512 if args.smoke else ram), "-display", "none" if args.smoke else "gtk"]
    for folder in ("qemu", "seabios"):
        cmd += ["-L", str(share / folder)]
    disk = state / "system.qcow2"
    variables = state / "vars.fd"
    if firmware:
        code = share / firmware.format("CODE")
        template = share / firmware.format("VARS")
        require(code.is_file() and template.is_file(), f"Missing UEFI files in {code.parent}")
        cmd += drive(code, "if=pflash,unit=0,format=raw,readonly=on")
        cmd += drive(variables, "if=pflash,unit=1,format=raw")
    else:
        bios = share / "seabios/bios-256k.bin"
        require(bios.is_file(), f"Missing {bios}")
        cmd += ["-bios", str(bios)]

    if args.start:
        require(disk.is_file() and not disk.is_symlink(), f"Missing local disk {disk}")
        if firmware:
            require(variables.is_file() and not variables.is_symlink(), f"Missing {variables}")
    else:
        require(shutil.which("qemu-img"), "Missing qemu-img")
        state.mkdir(mode=0o700, parents=True, exist_ok=False)
        subprocess.run(["qemu-img", "create", "-q", "-f", "qcow2", str(disk),
                        "256M" if args.smoke else "80G"], check=True)
        if firmware:
            shutil.copyfile(template, variables)

    arm = args.arch == "arm64"
    cmd += ["-device", "ramfb" if arm else "VGA", "-device", "qemu-xhci",
            "-device", "usb-kbd", "-device", "usb-tablet"]
    cmd += drive(disk, "if=none,id=osdisk,format=qcow2")
    controller = "nvme,serial=DJVUVM01" if arm else "ide-hd,bus=ide.0"
    cmd += ["-device", controller + ",drive=osdisk,bootindex=2"]
    if media:
        cmd += drive(media, "if=none,id=disc,format=raw,media=cdrom,readonly=on")
        reader = "usb-storage" if arm else "ide-cd,bus=ide.1"
        priority = "3" if args.start else "1"
        cmd += ["-device", reader + ",drive=disc,bootindex=" + priority]
    return cmd


def smoke(arch, cmd):
    """Observe guest CPU progress through QMP on standard I/O, without a socket."""
    with subprocess.Popen(cmd + ["-S", "-qmp", "stdio"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True) as proc:
        def execute(name, **arguments):
            msg = {"execute": name, "arguments": arguments}
            proc.stdin.write(json.dumps(msg) + "\n")
            proc.stdin.flush()
            for line in proc.stdout:
                reply = json.loads(line)
                if "event" in reply:
                    continue
                require("return" in reply, f"QMP {name}: {reply}")
                return reply["return"]
            raise SystemExit(f"QEMU stopped during {name}")

        def pc():
            info = execute("human-monitor-command", **{"command-line": "info registers"})
            match = re.search(r"\b(?:EIP|RIP|PC)\s*=\s*([0-9a-fA-F]+)", info)
            require(match, "QEMU did not report the program counter")
            return int(match[1], 16)

        watchdog = threading.Timer(30, proc.kill)
        watchdog.start()
        try:
            hello = json.loads(proc.stdout.readline() or "{}")
            require("QMP" in hello, "QEMU did not start")
            version = "{major}.{minor}.{micro}".format(**hello["QMP"]["version"]["qemu"])
            execute("qmp_capabilities")
            require(len(execute("query-cpus-fast")) == 2, "Expected two virtual CPUs")
            require(not execute("query-kvm")["enabled"], "KVM unexpectedly enabled")
            net = execute("human-monitor-command", **{"command-line": "info network"})
            require(not net.strip(), f"Unexpected networking: {net}")
            drives = {d["device"]: d["inserted"]["ro"] for d in execute("query-block")}
            require(drives.get("disc") and drives.get("osdisk") is False,
                    "Expected a read-only disc and a writable guest disk")
            before = pc()
            execute("cont")
            time.sleep(1)
            require(execute("query-status")["running"], "Guest stopped during startup")
            execute("stop")
            after = pc()
            require(before != after, "No firmware execution observed")
            execute("quit")
            require(proc.wait() == 0, "QEMU exited with an error")
            print(f"PASS {arch}: QEMU {version} TCG firmware PC {before:#x} -> {after:#x}")
        finally:
            watchdog.cancel()
            if proc.poll() is None:
                proc.kill()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("arch", choices=PROFILES)
    modes = parser.add_mutually_exclusive_group(required=True)
    modes.add_argument("--smoke", action="store_true", help="run a disposable firmware test")
    modes.add_argument("--install", type=Path, metavar="ISO", help="create a fresh guest")
    modes.add_argument("--start", action="store_true", help="boot an existing guest")
    parser.add_argument("--state", type=Path, help="parent of per-architecture VM directories")
    parser.add_argument("--media", type=Path, metavar="ISO", help="read-only test disc for --start")
    args = parser.parse_args()
    require(not args.media or args.start, "--media requires --start")
    if args.smoke:
        require(not args.state, "--smoke uses only temporary storage")
        with tempfile.TemporaryDirectory(prefix="djvu-vm-") as tmp:
            # Exercise the optical drive path without any licensed media.
            blank = Path(tmp) / "blank.iso"
            blank.write_bytes(bytes(65536))
            smoke(args.arch, command(args, Path(tmp) / args.arch, blank))
        return

    require(args.state, "Supply --state outside the source tree")
    root = Path(__file__).resolve().parents[2]
    state = args.state.expanduser().resolve() / args.arch
    require(not state.is_symlink() and root not in state.parents, "Choose a separate VM directory")
    media = args.install or args.media
    if media:
        media = media.expanduser().resolve()
        require(media.is_file() and media.stat().st_size, f"Missing or empty ISO: {media}")
    require(os.getenv("DISPLAY") or os.getenv("WAYLAND_DISPLAY"), "A local GTK display is required")
    if args.install:
        require(not state.exists(), f"{state} already exists. Use --start or a new --state")
    subprocess.run(command(args, state, media), check=True)


if __name__ == "__main__":
    try:
        main()
    except (OSError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from error
