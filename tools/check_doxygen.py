#!/usr/bin/env python3
"""Check a fresh public HTML reference and the XML that describes its API.

Local link validation adapts TMP1x2 tools/check_doxygen.py, copyright (c)
2026 THYMOS Solution s.r.o., Jan Havelka. See LICENSE and docs/source-adoption.md.
"""

from html.parser import HTMLParser
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from urllib.parse import unquote, urlsplit
import xml.etree.ElementTree as ET


ROOT = Path(__file__).resolve().parents[1]
PUBLIC = Path("include/TMP11x")
GUIDES = {"docs/cli-observations.md", "docs/troubleshooting.md"}


class HtmlPage(HTMLParser):
    def __init__(self):
        super().__init__()
        self.links = []
        self.anchors = set()

    def handle_starttag(self, tag, attrs):
        values = dict(attrs)
        for key in ("href", "src"):
            if values.get(key):
                self.links.append(values[key])
        if values.get("id"):
            self.anchors.add(values["id"])
        if tag == "a" and values.get("name"):
            self.anchors.add(values["name"])


def check_html(html):
    pages = {}
    for path in html.rglob("*.html"):
        page = HtmlPage()
        page.feed(path.read_text(encoding="utf-8"))
        page.close()
        pages[path] = page
    if html / "index.html" not in pages:
        raise ValueError("missing HTML landing page")
    for path, page in pages.items():
        for link in page.links:
            url = urlsplit(link)
            if url.scheme or url.netloc:
                continue
            target = (path.parent / unquote(url.path)).resolve() if url.path else path
            if not target.is_relative_to(html) or not target.is_file():
                raise ValueError(f"{path.name}: missing local target {link}")
            if url.fragment and target in pages and unquote(url.fragment) not in pages[target].anchors:
                raise ValueError(f"{path.name}: missing local anchor {link}")
    return pages


def check_inputs(xml):
    # Check the effective configuration too: a PDF or an empty directory in
    # INPUT could otherwise disappear before it ever reaches the XML index.
    config = ET.parse(xml / "Doxyfile.xml")
    inputs = {v.text for v in config.findall(".//option[@id='INPUT']/value")}
    if inputs != {PUBLIC.as_posix(), *GUIDES}:
        raise ValueError(f"unexpected Doxygen INPUT: {sorted(inputs)}")
    version = json.loads((ROOT / "library.json").read_bytes())["version"]
    if config.findtext(".//option[@id='PROJECT_NUMBER']/value") != version:
        raise ValueError(f"Doxygen rendered a different project version from {version}")
    for name, value in (("RECURSIVE", "NO"), ("EXTRACT_ALL", "NO"), ("EXTRACT_PRIVATE", "NO"),
                        ("WARNINGS", "YES"), ("WARN_IF_UNDOCUMENTED", "YES"),
                        ("WARN_IF_UNDOC_ENUM_VAL", "YES"), ("WARN_IF_DOC_ERROR", "YES"),
                        ("WARN_AS_ERROR", "FAIL_ON_WARNINGS")):
        if config.findtext(f".//option[@id='{name}']/value") != value:
            raise ValueError(f"expected Doxygen {name} = {value}")


def check_public_page(compound, page):
    """Require a readable description and a rendered anchor for each public member."""
    name = compound.findtext("compoundname")
    refid = compound.get("id")
    members = set()
    for member in compound.findall("sectiondef/memberdef"):
        if member.get("prot") != "public" or member.get("kind") == "friend":
            continue
        members.add(member.findtext("name"))
        for item in (member, *member.findall("enumvalue")):
            label = f"{name}::{item.findtext('name')}"
            descriptions = [item.find(tag) for tag in ("briefdescription", "detaileddescription")]
            if not any("".join(node.itertext()).strip() for node in descriptions if node is not None):
                raise ValueError(f"{label}: missing API description")
            anchor = item.get("id").removeprefix(refid + "_1")
            if anchor not in page.anchors:
                raise ValueError(f"{label}: missing rendered API anchor {anchor}")
    return members


def check_output(output):
    html = output / "html"
    xml = output / "xml"
    check_inputs(xml)
    pages = check_html(html)
    index = ET.parse(xml / "index.xml")
    inputs = set()
    guides = set()
    device_api = set()
    for entry in index.findall("compound"):
        refid = entry.get("refid")
        compound = ET.parse(xml / f"{refid}.xml").find("compounddef")
        kind = compound.get("kind")
        if kind == "file":
            inputs.add(compound.find("location").get("file").replace("\\", "/"))
        if kind not in {"class", "struct", "namespace", "page"}:
            continue
        path = html / f"{refid}.html"
        if compound.get("prot") == "private":
            if path in pages:
                raise ValueError(f"private implementation type published: {refid}")
            continue
        if path not in pages:
            raise ValueError(f"missing published page: {refid}")
        if kind == "page":
            guides.add(compound.find("location").get("file").replace("\\", "/"))
        else:
            members = check_public_page(compound, pages[path])
            if compound.findtext("compoundname") == "TMP11x::TMP11x":
                device_api = members
    expected = {(PUBLIC / path.name).as_posix() for path in (ROOT / PUBLIC).glob("*.h")} | GUIDES
    if inputs != expected or guides != GUIDES:
        raise ValueError(f"Doxygen file/page inventory differs: {sorted(inputs ^ expected)}, {sorted(guides ^ GUIDES)}")
    required = {"bind", "reset", "recover", "readRegister", "readEepromSnapshot", "tryReadFresh",
                "startRead", "poll", "takeResult"}
    if missing := required - device_api:
        raise ValueError(f"device operations missing from public reference: {sorted(missing)}")
    print(f"Doxygen {index.getroot().get('version')}: {len(inputs)} inputs, {len(pages)} HTML pages, "
          "public descriptions, anchors and local links passed")


def main():
    executable = shutil.which("doxygen")
    if not executable:
        print("Public documentation checks require Doxygen on PATH.", file=sys.stderr)
        return 1
    build = ROOT / "build"
    build.mkdir(exist_ok=True)
    subprocess.run([sys.executable, "-B", ROOT / "tools/check_version_sync.py"], check=True)
    with tempfile.TemporaryDirectory(dir=build, prefix="doxy-") as directory:
        output = Path(directory).resolve()
        config = (ROOT / "Doxyfile").read_text(encoding="utf-8")
        config += f'\nOUTPUT_DIRECTORY = "{output.as_posix()}"\nGENERATE_XML = YES\n'
        subprocess.run([executable, "-"], input=config.encode("utf-8"), cwd=ROOT, timeout=90, check=True)
        check_output(output)
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, ET.ParseError, subprocess.SubprocessError) as error:
        print(f"Doxygen check failed: {error}", file=sys.stderr)
        raise SystemExit(1)
