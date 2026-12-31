#!/usr/bin/env python3
"""Exercise the hosted Windows core runner's architecture check without Windows."""
import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest

spec = importlib.util.spec_from_file_location(
    "windows_build", Path(__file__).with_name("windows-build.py"))
windows = importlib.util.module_from_spec(spec)
spec.loader.exec_module(windows)


def fake_pe(machine):
    dos = bytearray(64)
    dos[:2] = b"MZ"
    struct.pack_into("<I", dos, 60, 64)
    return bytes(dos) + b"PE\0\0" + struct.pack("<H", machine)


class MachineTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.image = Path(self.temp.name) / "sample.exe"

    def test_correct_machines(self):
        for arch, machine in windows.MACHINES.items():
            with self.subTest(arch=arch):
                self.image.write_bytes(fake_pe(machine))
                windows.check_machine(self.image, arch)

    def test_wrong_machine(self):
        self.image.write_bytes(fake_pe(windows.MACHINES["x86"]))
        with self.assertRaisesRegex(SystemExit, "unexpected PE machine"):
            windows.check_machine(self.image, "arm64")

    def test_truncated_dos_header(self):
        self.image.write_bytes(b"MZ")
        with self.assertRaisesRegex(SystemExit, "invalid DOS header"):
            windows.check_machine(self.image, "x64")

    def test_truncated_pe_header(self):
        self.image.write_bytes(fake_pe(windows.MACHINES["x64"])[:-1])
        with self.assertRaisesRegex(SystemExit, "invalid PE signature"):
            windows.check_machine(self.image, "x64")

    def test_bad_pe_offset(self):
        data = bytearray(fake_pe(windows.MACHINES["x64"]))
        struct.pack_into("<I", data, 60, 0)
        self.image.write_bytes(data)
        with self.assertRaisesRegex(SystemExit, "invalid PE offset"):
            windows.check_machine(self.image, "x64")


if __name__ == "__main__":
    unittest.main()
