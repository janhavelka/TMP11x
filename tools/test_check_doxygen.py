#!/usr/bin/env python3
"""Regressions for public API visibility, warning failures and local links."""

from pathlib import Path
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET

import check_doxygen as docs


class PublicReferenceTests(unittest.TestCase):
    def setUp(self):
        build = docs.ROOT / "build"
        build.mkdir(exist_ok=True)
        scratch = tempfile.TemporaryDirectory(dir=build, prefix="doxy-test-")
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name).resolve()

    def test_asset_and_fragment(self):
        index = self.root / "index.html"
        index.write_text('<a href="part.html#word">register</a><img src="diagram.png">', encoding="utf-8")
        part = self.root / "part.html"
        part.write_text('<span id="word"></span>', encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "missing local target diagram.png"):
            docs.check_html(self.root)
        (self.root / "diagram.png").touch()
        self.assertEqual(len(docs.check_html(self.root)), 2)
        part.write_text('<span id="other"></span>', encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "missing local anchor part.html#word"):
            docs.check_html(self.root)

    def test_public_member_description_and_visibility(self):
        compound = ET.fromstring("""
            <compounddef id="device"><compoundname>Device</compoundname>
            <sectiondef><memberdef prot="public" kind="function" id="device_1aread">
            <name>read</name><briefdescription/></memberdef></sectiondef></compounddef>""")
        page = docs.HtmlPage()
        with self.assertRaisesRegex(ValueError, "Device::read: missing API description"):
            docs.check_public_page(compound, page)
        compound.find(".//briefdescription").text = "Read the stored temperature."
        with self.assertRaisesRegex(ValueError, "Device::read: missing rendered API anchor"):
            docs.check_public_page(compound, page)
        page.feed('<a id="aread"></a>')
        self.assertEqual(docs.check_public_page(compound, page), {"read"})

    def test_excluded_input_even_if_ignored_by_file_patterns(self):
        config = ET.Element("doxyfile")
        inputs = ET.SubElement(config, "option", id="INPUT")
        for value in (docs.PUBLIC.as_posix(), *docs.GUIDES, "docs/reference/source"):
            ET.SubElement(inputs, "value").text = value
        ET.ElementTree(config).write(self.root / "Doxyfile.xml")
        with self.assertRaisesRegex(ValueError, "unexpected Doxygen INPUT.*docs/reference/source"):
            docs.check_inputs(self.root)

    def test_real_doxygen_rejects_undocumented_member(self):
        header = self.root / "Sensor.h"
        documented = "/// @file Sensor.h\n\n/// An observable temperature sensor.\nstruct Sensor {\n"
        member = "  int counts; ///< Signed temperature in 1/128 degree Celsius.\n};\n"
        config = (docs.ROOT / "Doxyfile").read_text(encoding="utf-8")
        config += "\nINPUT = Sensor.h\nOUTPUT_DIRECTORY = output\n"
        for text, should_pass in ((member, True), ("  int counts;\n};\n", False)):
            header.write_text(documented + text, encoding="utf-8")
            result = subprocess.run(["doxygen", "-"], cwd=self.root, input=config, text=True,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
            if should_pass:
                self.assertEqual(result.returncode, 0, result.stdout)
            else:
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("counts", result.stdout)


if __name__ == "__main__":
    unittest.main()
