#!/usr/bin/env python3
"""Check DjVu XML round trips. Use PREFIX SOURCE --build BUILD for the C++ test."""
import argparse
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile
import unittest
from xml.etree import ElementTree as ET


class XMLRoundTrip(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.work = Path(temp.name)
        self.env = os.environ.copy()
        libs = self.env.get("LD_LIBRARY_PATH")
        self.env["LD_LIBRARY_PATH"] = str(prefix / "lib") + (":" + libs if libs else "")
        self.env["LC_ALL"] = "C.UTF-8"

    def tool(self, program, *args):
        result = subprocess.run(
            [prefix / "bin" / program, *args], cwd=self.work, env=self.env,
            check=True, stdout=subprocess.PIPE, timeout=45,
        )
        return result.stdout

    def export(self, document, *options):
        self.tool("djvutoxml", *options, document, "page.xml")
        return ET.parse(self.work / "page.xml")

    def blank(self, name):
        (self.work / "blank.pbm").write_bytes(b"P4\n16 16\n" + bytes(32))
        self.tool("cjb2", "blank.pbm", name)

    def set_text(self, name, script):
        (self.work / "ocr.sed").write_text(script, encoding="utf-8")
        self.tool("djvused", "-s", "-f", "ocr.sed", name)

    def test_parser_session(self):
        """One parser can discard edits and then update two documents before saving."""
        if build is None:
            self.skipTest("Pass --build with the build directory containing config.h")
        self.assertTrue((build / "config.h").is_file(), "Missing build config.h")
        lib = prefix / "lib"
        if (lib / "libdjvulibre.so").is_file():
            link = [f"-L{lib}", "-ldjvulibre"]
        else:
            self.assertTrue((lib / "libdjvulibre.a").is_file(), "Missing installed library")
            flags = subprocess.check_output(["pkg-config", "--static", "--libs",
                                             lib / "pkgconfig/ddjvuapi.pc"], text=True)
            link = shlex.split(flags)
        client = self.work / "xml-session"
        compiler = shlex.split(os.environ.get("CXX", "c++"))
        subprocess.run([*compiler, "-std=c++98", "-Wall", "-pthread", "-DHAVE_CONFIG_H",
                        f"-I{build}", f"-I{source / 'libdjvu'}", source / "tests/master2/xml-session.cpp",
                        *link, "-o", client], cwd=self.work, env=self.env, check=True, timeout=90)
        self.blank("blank.djvu")
        original = (self.work / "blank.djvu").read_bytes()
        replace, retain, discard = [self.work / f"{name}.djvu" for name in ("replace", "retain", "discard")]
        for path in (replace, retain, discard):
            path.write_bytes(original)
        subprocess.run([client, replace, retain, discard], cwd=self.work, env=self.env,
                       check=True, timeout=45)
        self.assertEqual(discard.read_bytes(), original)
        for path, expected in ((replace, b"recognized"), (retain, b"first")):
            self.assertEqual(self.tool("djvutxt", path).strip(), expected)
            titles = self.export(path).findall(".//METADATA/TITLE")
            self.assertEqual([title.text for title in titles], ["one"])

    def test_map_references_and_preservation(self):
        """#4. Restore the exported layers and preserve the omitted ones."""
        def layers():
            root = ET.fromstring(self.tool("djvutoxml", "--page", "1", "book.djvu"))
            words = [(w.text, w.get("coords")) for w in root.iter("WORD")]
            areas = [a.attrib for a in root.iter("AREA")]
            return words, areas

        book = source / "doc" / "djvulibre-book-ru.djvu"
        shutil.copyfile(book, self.work / "book.djvu")
        original = layers()
        self.assertTrue(all(original))
        for options, text, anno in [
            ((), True, True),
            (("--with-text",), True, False),
            (("--without-anno",), True, False),
            (("--with-anno",), False, True),
            (("--without-text",), False, True),
            (("--with-text", "--with-anno"), True, True),
            (("--without-text", "--without-anno"), False, False),
        ]:
            with self.subTest(options=options):
                shutil.copyfile(book, self.work / "book.djvu")
                xml = self.export("book.djvu", "--page", "1", *options)
                obj, = xml.iter("OBJECT")
                self.assertEqual(obj.find("HIDDENTEXT") is not None, text)
                maps = list(xml.iter("MAP"))
                if anno:
                    area_map, = maps
                    self.assertTrue(area_map.get("name"))
                    self.assertEqual(obj.get("usemap"), area_map.get("name"))
                else:
                    self.assertNotIn("usemap", obj.attrib)
                    self.assertFalse(maps)

                # Destroy only what the XML should restore, ruling out a no-op import.
                commands = ["select 1"]
                if text:
                    commands.append("remove-txt")
                if anno:
                    commands.append("remove-ant")
                if len(commands) > 1:
                    self.tool("djvused", "-s", "-e", "; ".join(commands), "book.djvu")
                    self.assertEqual(layers(), ([] if text else original[0],
                                                [] if anno else original[1]))
                self.tool("djvuxmlparser", "page.xml")
                self.assertEqual(layers(), original)

    def test_hidden_text_controls(self):
        """#7. XML 1.0 disallows form feed even in a character reference."""
        self.blank("line.djvu")
        raw = r"foo\fbar\013baz\035quux\037end A&B <x> Привет\t다음\rA\nB"
        expected = "foo bar baz quux end A&B <x> Привет\t다음\rA\nB"
        self.set_text("line.djvu", 'select 1\nset-txt\n'
                      f'(page 0 0 16 16 (line 1 1 15 15 "{raw}"))\n.\n')
        xml = self.export("line.djvu")
        self.assertEqual(xml.findtext(".//LINE").strip(), expected)
        self.tool("djvused", "-s", "-e", "remove-txt", "line.djvu")
        self.assertFalse(self.tool("djvutxt", "line.djvu").strip())
        self.tool("djvuxmlparser", "page.xml")
        self.assertEqual(self.export("line.djvu").findtext(".//LINE").strip(), expected)

    def test_hyphenated_words(self):
        """#12. Compare complete leaf words in consecutive lines before and after import."""
        self.blank("words.djvu")
        words = ["-leading", "a-b-c", "A--B", "x-", "a-&-b", "Север-Юг", "一-二", "5-6"]
        lines = [f'(line 0 {2*i} 15 {2*i+1} (word 0 {2*i} 15 {2*i+1} "{word}"))'
                 for i, word in enumerate(words)]
        self.set_text("words.djvu", "select 1\nset-txt\n(page 0 0 16 16 "
                      + " ".join(lines) + ")\n.\n")
        original = self.export("words.djvu", "--with-text")
        expected = [(node.text, node.get("coords")) for node in original.iter("WORD")]
        self.assertEqual([text for text, _ in expected], words)
        self.tool("djvused", "-s", "-e", "remove-txt", "words.djvu")
        self.assertFalse(self.tool("djvutxt", "words.djvu").strip())
        self.tool("djvuxmlparser", "page.xml")
        restored = self.export("words.djvu")
        self.assertEqual([(node.text, node.get("coords")) for node in restored.iter("WORD")],
                         expected)

    def test_page_parameter(self):
        """#25. An exported numeric ID takes precedence over a positional number."""
        names = ["200", "1", "a & b.djvu", "Тест.djvu"]
        for name in names:
            self.blank(name)
        self.tool("djvm", "-c", "pages.djvu", *names)
        self.set_text("pages.djvu", "".join(
            f'select {i}\nset-txt\n(page 0 0 16 16 (line 1 1 15 15 "text-{i}"))\n.\n'
            for i in range(1, 5)))
        xml = self.export("pages.djvu", "--with-text")
        body = xml.find("BODY")
        objects = body.findall("OBJECT")
        params = [obj.find("PARAM[@name='PAGE']") for obj in objects]
        self.assertEqual([p.get("value") for p in params], names)
        for fallback in (False, True):
            if fallback:
                params[2].set("value", "3")
                params[3].set("value", "4")
            body[:] = objects[::-1]
            xml.write(self.work / "edited.xml", encoding="utf-8", xml_declaration=True)
            self.tool("djvused", "-s", "-e", "remove-txt", "pages.djvu")
            self.tool("djvuxmlparser", "edited.xml")
            for number in range(1, 5):
                self.assertEqual(self.tool("djvutxt", f"--page={number}", "pages.djvu").decode().strip(),
                                 f"text-{number}")
        for invalid in ("0", "999", "missing.djvu"):
            params[3].set("value", invalid)
            xml.write(self.work / "edited.xml", encoding="utf-8", xml_declaration=True)
            result = subprocess.run([prefix / "bin/djvuxmlparser", "edited.xml"], cwd=self.work,
                                    env=self.env, stderr=subprocess.PIPE, timeout=30)
            self.assertGreater(result.returncode, 0)
            self.assertTrue(result.stderr)

    def test_word_and_page_identity(self):
        """#12 and #25. Match hyphenated words to page IDs independently of map names."""
        pages = ["web1990gard_p173.djvu", "web1990gard_p174.djvu"]
        words = ["Page-173", "Тест-174-A"]
        for page in pages:
            self.blank(page)
        self.tool("djvm", "-c", "book.djvu", *pages)
        self.set_text("book.djvu", "".join(
            f'select {i}\nset-txt\n(page 0 0 16 16 (line 1 1 15 15 '
            f'(word 1 1 15 15 "{word}")))\n.\n'
            for i, word in enumerate(words, 1)
        ))
        xml = self.export("book.djvu")
        self.assertEqual([w.text for w in xml.iter("WORD")], words)
        body = xml.find("BODY")
        objects = body.findall("OBJECT")
        maps = body.findall("MAP")
        self.assertEqual([o.find("PARAM[@name='PAGE']").get("value") for o in objects], pages)
        self.assertEqual(len(maps), len(objects))
        for i, (obj, area_map) in enumerate(zip(objects, maps)):
            obj.set("usemap", f"map-{i}")
            area_map.set("name", f"map-{i}")
        # A positional import would now put the words on the wrong pages.
        body[:] = objects[::-1] + maps
        xml.write(self.work / "edited.xml", encoding="utf-8", xml_declaration=True)
        self.tool("djvused", "-s", "-e", "remove-txt", "book.djvu")
        self.assertFalse(self.tool("djvutxt", "book.djvu").strip())
        self.tool("djvuxmlparser", "edited.xml")
        for i, word in enumerate(words, 1):
            text = self.tool("djvutxt", f"--page={i}", "book.djvu")
            self.assertEqual(text.decode("utf-8").strip(), word)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("--build", type=Path, help="directory with the matching config.h")
    args = parser.parse_args()
    prefix, source = args.prefix.resolve(), args.source.resolve()
    build = args.build.resolve() if args.build else None
    if build is None and (source / "config.h").is_file():
        build = source
    unittest.main(argv=[__file__], verbosity=2)
