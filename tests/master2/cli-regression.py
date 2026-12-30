#!/usr/bin/env python3
"""Exercise c44, cjb2, djvumake and djvm on temporary local files. Usage: PREFIX [full|small]."""
import io
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from PIL import Image, ImageDraw

prefix = Path(sys.argv[1]).resolve()
profile = sys.argv[2] if len(sys.argv) > 2 else "full"
if profile not in ("full", "small"):
    raise SystemExit("Use the full or small profile")


class CliTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.work = Path(temp.name)
        self.env = os.environ.copy()
        self.env["LD_LIBRARY_PATH"] = os.pathsep.join(
            filter(None, [str(prefix / "lib"), self.env.get("LD_LIBRARY_PATH")]))
        self.pages = []
        for i in range(3):
            page = Image.new("1", (251 + i * 3, 181 + i * 4), 1)
            ImageDraw.Draw(page).rectangle((15 + i * 50, 24, 52 + i * 50, 86), fill=0)
            self.pages.append(page)
            page.save(self.work / f"p{i}.pbm")

    def tool(self, tool, *args, success=True):
        result = subprocess.run([prefix / "bin" / tool, *args], cwd=self.work,
                                env=self.env, capture_output=True, timeout=30)
        self.assertEqual(result.returncode == 0, success, result.stderr)
        return result.stdout

    def check_pages(self, filename, indices):
        self.assertEqual(int(self.tool("djvused", "-e", "n", filename)), len(indices))
        for index, expected in enumerate(indices, 1):
            data = self.tool("ddjvu", "-1", "-format=pbm", f"-page={index}", filename, "-")
            with Image.open(io.BytesIO(data)) as decoded:
                self.assertEqual(decoded.size, self.pages[expected].size)
                self.assertEqual(decoded.tobytes(), self.pages[expected].tobytes())

    def test_c44_options(self):
        image = self.pages[0].convert("RGB")
        ImageDraw.Draw(image).ellipse((20, 50, 180, 120), fill=(191, 68, 23))
        image.save(self.work / "color.ppm")
        image.convert("L").save(self.work / "gray.pgm")
        self.tool("c44", "-crcbhalf", "-crcbdelay", "2", "-slice", "50+20",
                  "-dpi", "240", "-gamma", "1.9", "color.ppm")
        self.tool("c44", "color.ppm", "-crcbdelay", "2", "-crcbhalf",
                  "-slice", "50,70", "-gamma", "1.9", "-dpi", "240", "explicit.djvu")
        self.assertEqual((self.work / "color.djvu").read_bytes(),
                         (self.work / "explicit.djvu").read_bytes())
        dump = self.tool("djvudump", "color.djvu")
        self.assertIn(b"240 dpi", dump)
        self.assertEqual(dump.count(b"BG44"), 2)
        for option, value, size in (("-bpp", "0.5", round(image.width * image.height / 16)),
                                    ("-percent", "1", (self.work / "gray.pgm").stat().st_size // 100)):
            with self.subTest(option=option):
                for flag, target, dest in ((option, value, "target.djvu"),
                                           ("-size", str(size), "size.djvu")):
                    self.tool("c44", flag, target, "-mask", "p0.pbm", "gray.pgm", dest)
                self.assertEqual((self.work / "target.djvu").read_bytes(),
                                 (self.work / "size.djvu").read_bytes())

    def test_c44_bad_options(self):
        self.pages[0].convert("RGB").save(self.work / "color.ppm")
        output = self.work / "existing.djvu"
        output.write_bytes(b"untouched")
        for options in ("-percent", "-bpp 1 -size 40", "-size 40 -percent 1",
                        "-slice 50 -slice 60", "-decibel 18 -decibel 20", "-dbfrac 0",
                        "-mask p0.pbm -mask p0.pbm", "-dpi 24", "-gamma 5",
                        "-crcbdelay 100", "-crcbhalf -crcbnormal",
                        "-crcbfull -crcbdelay 1", "-crcbdelay 1 -crcbnone"):
            with self.subTest(options=options):
                result = subprocess.run([prefix / "bin" / "c44", "color.ppm", output,
                                         *options.split()], cwd=self.work, env=self.env,
                                        capture_output=True, timeout=30)
                self.assertEqual(result.returncode, 1)
                self.assertTrue(result.stderr)
                self.assertEqual(output.read_bytes(), b"untouched")

    def test_djvumake_palette(self):
        self.tool("cjb2", "p0.pbm", "mask.djvu")
        mask, zones = "Sjbz=mask.djvu", "FGbz=#ff0000:0,0,100,180"
        self.tool("djvumake", "early.djvu", "INFO=,,240", zones, mask)
        self.tool("djvumake", "late.djvu", "INFO=251,181,240", mask, zones)
        self.assertEqual((self.work / "early.djvu").read_bytes(),
                         (self.work / "late.djvu").read_bytes())
        dump = self.tool("djvudump", "early.djvu")
        for marker in (b"251x181", b"240 dpi", b"Sjbz", b"FGbz", b"BG44"):
            self.assertIn(marker, dump)

    def test_djvumake_background(self):
        self.pages[0].convert("RGB").save(self.work / "color.ppm")
        self.tool("c44", "-slice", "43,65,88", "color.ppm", "photo.djvu")
        self.tool("djvuextract", "photo.djvu", "BG44=bg.iw44")
        info = "INFO=251,181,300"
        self.tool("djvumake", "whole.djvu", info, "BG44=bg.iw44")
        self.tool("djvumake", "split.djvu", info, "BG44=bg.iw44:1", "BG44=:2")
        self.assertEqual((self.work / "whole.djvu").read_bytes(),
                         (self.work / "split.djvu").read_bytes())
        self.assertEqual(self.tool("djvudump", "split.djvu").count(b"BG44"), 3)
        for args in (("INFO=251,181,24",), ("INFO=251x181",), ("INFO=1,2,300,4",),
                     (info, "BG44=:1"), (info, "BG44=bg.iw44:0"),
                     (info, "BG44=bg.iw44:1", "BG44=bg.iw44:2")):
            with self.subTest(args=args):
                self.tool("djvumake", "bad.djvu", *args, success=False)
                self.assertFalse((self.work / "bad.djvu").exists())

    def test_pbm(self):
        self.tool("cjb2", "p0.pbm", "single.djvu")
        self.assertEqual((self.work / "single.djvu").read_bytes()[12:16], b"DJVU")
        self.check_pages("single.djvu", [0])
        self.tool("cjb2", "p1.pbm", "p0.pbm", "p1.pbm", "order.djvu")
        self.check_pages("order.djvu", [1, 0, 1])

    def test_comma(self):
        name = "p0.pbm,p1.pbm"
        self.tool("cjb2", name, "list.djvu")
        self.check_pages("list.djvu", [0, 1])
        (self.work / "p2.pbm").rename(self.work / name)
        self.tool("cjb2", name, "literal.djvu")
        self.check_pages("literal.djvu", [2])

    @unittest.skipUnless(profile == "full", "requires TIFF")
    def test_tiff(self):
        self.pages[0].save(self.work / "two.tif", save_all=True,
                           append_images=self.pages[1:2], dpi=(240, 240))
        self.tool("cjb2", "two.tif", "p2.pbm", "mixed.djvu")
        self.check_pages("mixed.djvu", [0, 1, 2])
        dump = self.tool("djvudump", "mixed.djvu")
        self.assertEqual(dump.count(b"240 dpi"), 2)
        self.assertEqual(dump.count(b"300 dpi"), 1)
        self.tool("cjb2", "-dpi", "400", "two.tif", "two.djvu")
        self.check_pages("two.djvu", [0, 1])
        self.assertEqual(self.tool("djvudump", "two.djvu").count(b"400 dpi"), 2)

    @unittest.skipUnless(profile == "full", "requires TIFF")
    def test_later_page_error(self):
        self.pages[0].save(self.work / "color.tif", save_all=True,
                           append_images=[self.pages[1].convert("RGB")])
        dest = self.work / "already.djvu"
        dest.write_bytes(b"untouched")
        self.tool("cjb2", "color.tif", dest, success=False)
        self.assertEqual(dest.read_bytes(), b"untouched")

    def test_dash(self):
        for i in range(2):
            self.tool("cjb2", f"p{i}.pbm", f"p{i}.djvu")
        literal = self.work / "-"
        for output in ("./-", literal):
            self.assertEqual(self.tool("djvm", "-c", output, "p0.djvu", "p1.djvu"), b"")
            self.check_pages("./-", [0, 1])
            before = literal.read_bytes()
            data = self.tool("djvm", "-c", "-", "p1.djvu")
            self.assertEqual(literal.read_bytes(), before)
            (self.work / "stdout.djvu").write_bytes(data)
            self.check_pages("stdout.djvu", [1])
            literal.unlink()


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]], verbosity=2)
