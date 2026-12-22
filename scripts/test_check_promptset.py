#!/usr/bin/env python3
"""Negative tests proving the promptset integrity checker rejects corruption."""
from __future__ import annotations

import json
import re
import shutil
import tempfile
import unittest
from pathlib import Path

from check_promptset import COVERAGE_IDS, LOCAL_LINK, validate

ROOT = Path(__file__).resolve().parent.parent


def preserve_link_targets(source, destination):
    """Keep valid non-document links without copying code, builds or archives."""
    for path in list(source.glob("*.md")) + list((source / "docs").rglob("*.md")):
        text = re.sub(r"```.*?```", "", path.read_text(encoding="utf-8"), flags=re.S)
        for href in LOCAL_LINK.findall(text):
            href = href.strip().split("#", 1)[0]
            if not href or href.startswith(("http://", "https://", "mailto:", "skills://")):
                continue
            original = (path.parent / href).resolve()
            if not original.exists() or not original.is_relative_to(source.resolve()):
                continue
            target = destination / original.relative_to(source.resolve())
            if target.exists():
                continue
            if original.is_dir():
                target.mkdir(parents=True, exist_ok=True)
            else:
                target.parent.mkdir(parents=True, exist_ok=True)
                target.touch()


class PromptsetCheckerTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name) / "source"
        self.root.mkdir()
        # Keep navigation targets, not .git, build outputs or vendor PDF bytes.
        for path in list(ROOT.glob("*.md")) + [ROOT / "LICENSE"] + list((ROOT / "docs").rglob("*")) + list((ROOT / "scripts").glob("*.py")):
            if not path.is_file() or "__pycache__" in path.parts or ".review" in path.parts:
                continue
            target = self.root / path.relative_to(ROOT)
            target.parent.mkdir(parents=True, exist_ok=True)
            if path.suffix in {".md", ".json", ".py"}:
                shutil.copyfile(path, target)
            else:
                target.touch()
        for name in ("scripts/pio.cmd", ".gitignore", ".gitattributes"):
            if (ROOT / name).is_file():
                (self.root / name).touch()
        preserve_link_targets(ROOT, self.root)

    def test_actual_promptset(self):
        self.assertEqual(validate(self.root), [])

    def test_missing_stage(self):
        (self.root / "docs/prompts/deferred/34_arduino-examples.md").unlink()
        self.assertTrue(any("missing stage file" in s for s in validate(self.root)))

    def test_forward_dependency(self):
        path = self.root / "docs/prompts/SEQUENCE.json"
        info = json.loads(path.read_text(encoding="utf-8"))
        info["prompts"][0]["depends_on"] = [2]
        path.write_text(json.dumps(info), encoding="utf-8")
        self.assertTrue(any("bad dependencies" in s for s in validate(self.root)))

    def test_audit_gate_uses_execution_order(self):
        path = self.root / "docs/prompts/SEQUENCE.json"
        info = json.loads(path.read_text(encoding="utf-8"))
        prompts = info["prompts"]
        audit = next(i for i, item in enumerate(prompts) if item["id"] == 45)
        self.assertEqual([item["id"] for item in prompts[audit - 1:audit + 2]], [7, 45, 8])
        self.assertIn(45, prompts[audit + 1]["depends_on"])
        prompts[audit], prompts[audit + 1] = prompts[audit + 1], prompts[audit]
        path.write_text(json.dumps(info), encoding="utf-8")
        errors = validate(self.root)
        self.assertTrue(any("prompt 8: bad dependencies" in error for error in errors))
        self.assertTrue(any("artifact audit-1-7 producer 45 is not an earlier stage" in error
                            for error in errors))

    def test_stage_tables_follow_manifest_order(self):
        for filename, message in (("README.md", "README index"), ("HANDOFFS.md", "HANDOFFS inventory")):
            with self.subTest(file=filename):
                path = self.root / "docs/prompts" / filename
                original = path.read_text(encoding="utf-8")
                lines = original.splitlines()
                audit = next(i for i, line in enumerate(lines) if line.startswith("| 45 |"))
                lines[audit], lines[audit + 1] = lines[audit + 1], lines[audit]
                path.write_text("\n".join(lines) + "\n", encoding="utf-8")
                self.assertEqual(validate(self.root), [f"{message} order differs from SEQUENCE.json"])
                path.write_text(original, encoding="utf-8")

    def test_missing_required_section(self):
        path = self.root / "docs/prompts/deferred/34_arduino-examples.md"
        path.write_text(path.read_text(encoding="utf-8").replace("## Source audit", "## Sources"), encoding="utf-8")
        self.assertTrue(any("missing heading Source audit" in s for s in validate(self.root)))

    def test_broken_local_link(self):
        path = self.root / "docs/prompts/README.md"
        with path.open("a", encoding="utf-8") as f:
            f.write("\n[Broken](missing_file.md)\n")
        self.assertTrue(any("broken link" in s for s in validate(self.root)))

    def test_prose_dependency_mismatch(self):
        path = self.root / "docs/prompts/deferred/65_audit-64.md"
        path.write_text(path.read_text(encoding="utf-8").replace(
            "Prerequisites: [64](64_hil-nonvolatile-bus.md).", "Prerequisites: None."), encoding="utf-8")
        self.assertTrue(any("prose prerequisites differ" in s for s in validate(self.root)))

    def test_index_mismatch(self):
        path = self.root / "docs/prompts/README.md"
        path.write_text(path.read_text(encoding="utf-8").replace(
            "| 1 | software |", "| 3 | software |", 1), encoding="utf-8")
        self.assertTrue(any("README index differs" in s for s in validate(self.root)))

    def test_duplicate_index_row(self):
        path = self.root / "docs/prompts/README.md"
        text = path.read_text(encoding="utf-8")
        row = next(line for line in text.splitlines() if line.startswith("| 1 |"))
        path.write_text(text + "\n" + row + "\n", encoding="utf-8")
        self.assertTrue(any("duplicate stage 1" in s for s in validate(self.root)))

    def test_wrong_manifest_shape(self):
        path = self.root / "docs/prompts/SEQUENCE.json"
        info = json.loads(path.read_text(encoding="utf-8"))
        path.write_text("[]", encoding="utf-8")
        self.assertIn("SEQUENCE.json must be an object", validate(self.root))
        for kind in ([], {}, None):
            with self.subTest(kind=kind):
                info["prompts"][0]["kind"] = kind
                path.write_text(json.dumps(info), encoding="utf-8")
                self.assertTrue(any("unrecognized kind" in s for s in validate(self.root)))

    def test_boolean_dependency(self):
        path = self.root / "docs/prompts/SEQUENCE.json"
        info = json.loads(path.read_text(encoding="utf-8"))
        info["prompts"][1]["depends_on"] = [True]
        path.write_text(json.dumps(info), encoding="utf-8")
        self.assertTrue(any("bad dependencies" in s for s in validate(self.root)))

    def test_title_mismatch(self):
        path = self.root / "docs/prompts/deferred/34_arduino-examples.md"
        path.write_text(path.read_text(encoding="utf-8").replace(
            "# 34 — Implement Arduino/PlatformIO adapters and reusable example", "# 34 — Wrong task"),
            encoding="utf-8")
        self.assertTrue(any("title differs" in s for s in validate(self.root)))

    def test_empty_stage(self):
        (self.root / "docs/prompts/deferred/34_arduino-examples.md").write_text("", encoding="utf-8")
        self.assertTrue(any("title differs" in s for s in validate(self.root)))

    def edit_handoff(self, stage, field, value, sync_prose=True):
        path = self.root / "docs/prompts/SEQUENCE.json"
        info = json.loads(path.read_text(encoding="utf-8"))
        item = next(item for item in info["prompts"] if item["id"] == stage)
        item[field] = value
        path.write_text(json.dumps(info), encoding="utf-8")
        prompt = self.root / "docs/prompts" / item["file"]
        if sync_prose and prompt.is_file():
            label = field.capitalize() + ":"
            text = label + " " + (", ".join(f"`{v}`" for v in value) or "None") + "."
            prompt.write_text(re.sub(rf"^{label}.*$", text,
                                    prompt.read_text(encoding="utf-8"), flags=re.M), encoding="utf-8")

    def test_handoff_unknown_producer(self):
        self.edit_handoff(2, "consumes", ["missing-artifact"])
        self.assertTrue(any("has no producer" in s for s in validate(self.root)))

    def test_handoff_future_or_self_producer(self):
        for name in ("ti-archive", "tooling-plan"):
            with self.subTest(artifact=name):
                self.edit_handoff(2, "consumes", [name])
                self.assertTrue(any("not an earlier stage" in s for s in validate(self.root)))

    def test_handoff_requires_dependency_path(self):
        # Stage 34 precedes host CLI37 in the sequence but is deliberately
        # optional for host work. Naming its artifact cannot add that edge.
        self.edit_handoff(37, "consumes", ["arduino-adapter-source"])
        self.assertTrue(any("outside dependency closure" in s for s in validate(self.root)))

    def test_handoff_transitive_input_is_allowed(self):
        # Stage4 -> stage3 -> stage1 provides a valid indirect producer.
        self.edit_handoff(4, "consumes", ["ti-archive", "ecosystem-audit"])
        self.assertEqual(validate(self.root), [])

    def test_handoff_duplicate_producer(self):
        self.edit_handoff(2, "produces", ["ecosystem-audit"])
        self.assertTrue(any("duplicate producer" in s for s in validate(self.root)))

    def test_handoff_invalid_lists(self):
        for value in (None, {}, "ecosystem-audit", [True], [{}], ["Bad_ID"]):
            with self.subTest(value=value):
                self.edit_handoff(2, "consumes", value, sync_prose=False)
                self.assertTrue(any("invalid consumes artifact list" in s for s in validate(self.root)))
        self.edit_handoff(2, "produces", [], sync_prose=False)
        self.assertTrue(any("invalid produces artifact list" in s for s in validate(self.root)))

    def test_handoff_duplicate_input(self):
        self.edit_handoff(2, "consumes", ["ecosystem-audit", "ecosystem-audit"])
        self.assertTrue(any("duplicate consumes artifact ID" in s for s in validate(self.root)))

    def test_handoff_prose_mismatch(self):
        self.edit_handoff(65, "consumes", [], sync_prose=False)
        self.assertTrue(any("prose consumes differs" in s for s in validate(self.root)))

    def test_handoff_inventory_mismatch(self):
        path = self.root / "docs/prompts/HANDOFFS.md"
        path.write_text(path.read_text(encoding="utf-8").replace(
            "| 1 | `ecosystem-audit` |", "| 1 | `wrong-artifact` |"), encoding="utf-8")
        self.assertTrue(any("HANDOFFS outputs differ" in s for s in validate(self.root)))

    def test_handoff_inventory_missing_or_duplicate_stage(self):
        path = self.root / "docs/prompts/HANDOFFS.md"
        original = path.read_text(encoding="utf-8")
        row = next(line for line in original.splitlines() if line.startswith("| 1 |"))
        path.write_text(original.replace(row + "\n", ""), encoding="utf-8")
        self.assertTrue(any("HANDOFFS inventory must contain" in s for s in validate(self.root)))
        path.write_text(original + "\n" + row + "\n", encoding="utf-8")
        self.assertTrue(any("duplicate stage 1 in HANDOFFS" in s for s in validate(self.root)))

    def test_missing_handoff_contract(self):
        (self.root / "docs/prompts/HANDOFFS.md").unlink()
        self.assertTrue(any("missing shared contract: HANDOFFS.md" in s for s in validate(self.root)))

    def test_non_ascii_or_excessive_table_stage_number(self):
        for filename in ("HANDOFFS.md", "README.md"):
            path = self.root / "docs/prompts" / filename
            original = path.read_text(encoding="utf-8")
            for numeral in ("²", "9" * 5000):
                with self.subTest(file=filename, numeral=numeral[:10]):
                    path.write_text(original.replace("| 1 |", f"| {numeral} |", 1), encoding="utf-8")
                    self.assertTrue(any("invalid stage number" in s for s in validate(self.root)))
            path.write_text(original, encoding="utf-8")

    def test_duplicate_manifest_key(self):
        path = self.root / "docs/prompts/SEQUENCE.json"
        original = path.read_text(encoding="utf-8")
        for field in ("consumes", "produces", "depends_on"):
            with self.subTest(field=field):
                duplicate = original.replace(f'"{field}":', f'"{field}": [], "{field}":', 1)
                path.write_text(duplicate, encoding="utf-8")
                self.assertTrue(any("duplicate JSON key" in s for s in validate(self.root)))

    def retired_text(self, relative):
        return (self.root / relative).read_text(encoding="utf-8")

    def test_retired_stage_files_must_be_absent(self):
        for name in ("docs/prompts/1_ecosystem-core-audit.md", "docs/reports/prompt_1.md"):
            with self.subTest(name=name):
                (self.root / name).write_text("# restored\n", encoding="utf-8")
                self.assertTrue(any("prompt 1: retired stage file or report still present" in s
                                    for s in validate(self.root)))
                (self.root / name).unlink()

    def test_retired_references_need_permalinks(self):
        path = self.root / "docs/variants.md"
        original = self.retired_text("docs/variants.md")
        for text in ("[Stage 5](prompts/5_register-ledger.md)", "See `docs/reports/prompt_5.md`."):
            with self.subTest(text=text):
                path.write_text(original + "\n" + text + "\n", encoding="utf-8")
                self.assertTrue(any("retired path named outside a permalink" in s
                                    for s in validate(self.root)))
        path.write_text(original, encoding="utf-8")
        self.assertEqual(validate(self.root), [])

    def test_retired_index_row_uses_permalink(self):
        path = self.root / "docs/prompts/README.md"
        text = self.retired_text("docs/prompts/README.md")
        row = next(line for line in text.splitlines() if line.startswith("| 1 |"))
        relative = re.sub(r"\(https://[^)]*\)", "(1_ecosystem-core-audit.md)", row)
        path.write_text(text.replace(row, relative), encoding="utf-8")
        self.assertTrue(any("prompt 1: README index differs" in s for s in validate(self.root)))

    def test_agentcore_queue(self):
        path = self.root / "docs/prompts/SEQUENCE.json"
        prompts = json.loads(path.read_text(encoding="utf-8"))["prompts"]
        self.assertEqual([p["id"] for p in prompts if p.get("archived") is not True], [])
        self.assertEqual([p["id"] for p in prompts if "agentcore_deferred" in p],
                         [34, 35, 40, 70, 79, 64, 65, 68])

    def test_chip_and_reduction_promptsets(self):
        docs = self.root / "docs/prompts"
        prompts = json.loads((docs / "SEQUENCE.json").read_text(encoding="utf-8"))["prompts"]
        stages = {p["id"]: p for p in prompts}
        for n in range(71, 79):
            self.assertIs(stages[n]["retired"], True)
        archive = "https://github.com/janhavelka/TMP11x/blob"
        for guide, ids in (("CHIP_FEATURES.md", range(71, 76)),
                           ("SCOPE_REDUCTION.md", range(76, 79))):
            rows = re.findall(r"^\| \[(\d+)\]\(([^)]+)\)", (docs / guide).read_text(encoding="utf-8"), re.M)
            expected = []
            for n in ids:
                target = stages[n]["file"]
                if stages[n].get("retired"):
                    target = f"{archive}/{stages[n]['retired_commit']}/docs/prompts/{target}"
                expected.append((str(n), target))
            self.assertEqual(rows, expected)
        for n in range(71, 79):
            self.assertEqual(stages[n]["kind"], "audit" if n in (75, 78) else "software")
            if n > 71:
                self.assertIn(n - 1, stages[n]["depends_on"])
                self.assertIn(stages[n - 1]["produces"][0], stages[n]["consumes"])
        self.assertEqual(stages[79]["kind"], "physical")
        for n, artifact in ((73, "chip-test-map"), (64, "chip-test-routes"),
                            (79, "chip-test-routes"), (68, "reversible-chip-evidence"),
                            (44, "chip-feature-audit"), (44, "scope-audit")):
            self.assertIn(artifact, stages[n]["consumes"])

    def test_agentcore_archive_flags(self):
        path = self.root / "docs/prompts/SEQUENCE.json"
        original = path.read_text(encoding="utf-8")
        for stage, flag in ((1, None), (61, False), (34, None), (44, True), (44, "false")):
            with self.subTest(stage=stage, flag=flag):
                info = json.loads(original)
                item = next(p for p in info["prompts"] if p["id"] == stage)
                if flag is True:
                    # An ordinary active stage cannot be hidden from the queue.
                    del item["retired"]
                    del item["retired_commit"]
                if flag is None:
                    del item["archived"]
                else:
                    item["archived"] = flag
                path.write_text(json.dumps(info), encoding="utf-8")
                self.assertIn(f"prompt {stage}: archived must match retirement or deferral",
                              validate(self.root))

    def test_agentcore_deferral_preserves_open_stage_checks(self):
        path = self.root / "docs/prompts/SEQUENCE.json"
        info = json.loads(path.read_text(encoding="utf-8"))
        for item in info["prompts"]:
            if item["id"] == 1:
                item["agentcore_deferred"] = "Already retired"
            if item["id"] == 34:
                item["agentcore_deferred"] = " "
        path.write_text(json.dumps(info), encoding="utf-8")
        (self.root / "docs/prompts/deferred/35_idf-examples.md").unlink()
        errors = validate(self.root)
        for stage in (1, 34):
            self.assertIn(f"prompt {stage}: deferral requires an open stage and a reason", errors)
        self.assertTrue(any("missing stage file" in s for s in errors))

    def test_deferred_queue_cannot_fall_back_to_numbered_files(self):
        guard = self.root / "docs/prompts/deferred/SEQUENCE.json"
        guard.unlink()
        self.assertTrue(any("invalid deferred/SEQUENCE.json" in e for e in validate(self.root)))
        guard.write_text('{"prompts":[{"file":"65_audit-64.md"}]}', encoding="utf-8")
        self.assertTrue(any("standalone queue empty" in e for e in validate(self.root)))

    def test_deferred_paths_and_inventory(self):
        docs = self.root / "docs/prompts"
        manifest = docs / "SEQUENCE.json"
        plan = json.loads(manifest.read_text(encoding="utf-8"))
        for item in plan["prompts"]:
            if item["id"] == 34:
                item["file"] = "34_arduino-examples.md"
            if item["id"] == 44:
                item["file"] = "deferred/44_final-independent-audit.md"
        manifest.write_text(json.dumps(plan), encoding="utf-8")
        (docs / "deferred/80_unlisted.md").touch()
        errors = validate(self.root)
        for stage in (34, 44):
            self.assertTrue(any(f"invalid prompt id or filename: {stage} " in e for e in errors))
        self.assertTrue(any("deferred/80_unlisted.md" in e for e in errors))

    def test_retired_commit_is_specific_to_the_stage(self):
        path = self.root / "docs/prompts/SEQUENCE.json"
        info = json.loads(path.read_text(encoding="utf-8"))
        item = next(p for p in info["prompts"] if p["id"] == 61)
        history = self.root / "docs/development-history.md"
        text = history.read_text(encoding="utf-8")
        wrong = text.replace(item["retired_commit"] + "/docs/reports/prompt_61.md",
                             info["retired_commit"] + "/docs/reports/prompt_61.md")
        history.write_text(wrong, encoding="utf-8")
        self.assertTrue(any("retired path named outside a permalink" in s and "prompt_61.md" in s
                            for s in validate(self.root)))
        history.write_text(text, encoding="utf-8")
        item["retired_commit"] = "bad"
        path.write_text(json.dumps(info), encoding="utf-8")
        self.assertIn("prompt 61: expected a 40-digit lowercase retired_commit", validate(self.root))

    def test_retired_manifest_fields(self):
        path = self.root / "docs/prompts/SEQUENCE.json"
        info = json.loads(path.read_text(encoding="utf-8"))
        for commit in (None, "abc", "A" * 40):
            with self.subTest(commit=commit):
                info["retired_commit"] = commit
                path.write_text(json.dumps(info), encoding="utf-8")
                self.assertTrue(any("40-digit lowercase retired_commit" in s for s in validate(self.root)))
        info["retired_commit"] = "0" * 40
        info["prompts"][0]["retired"] = "yes"
        path.write_text(json.dumps(info), encoding="utf-8")
        self.assertTrue(any("retired must be true" in s for s in validate(self.root)))

    def test_fixture_excludes_repository_and_pdf_bytes(self):
        self.assertFalse((self.root / ".git").exists())
        self.assertTrue(all(path.stat().st_size == 0 for path in self.root.rglob("*.pdf")))

    def test_fixture_preserves_future_source_link(self):
        header = self.root / "include/TMP11x/TMP11x.h"
        header.parent.mkdir(parents=True, exist_ok=True)
        header.write_text("// future public header\n", encoding="utf-8")
        with (self.root / "README.md").open("a", encoding="utf-8") as output:
            output.write("\n[Public header](include/TMP11x/TMP11x.h)\n")
        destination = Path(self.tmp.name) / "linked-targets"
        preserve_link_targets(self.root, destination)
        copied = destination / "include/TMP11x/TMP11x.h"
        self.assertTrue(copied.is_file())
        self.assertEqual(copied.stat().st_size, 0)

    def test_coverage_missing_duplicate_and_unknown_id(self):
        path = self.root / "docs/prompts/FULL_COVERAGE.md"
        original = path.read_text(encoding="utf-8")
        row = next(line for line in original.splitlines() if line.startswith("| R01 |"))
        for replacement, expected in (("", "requirement inventory differs"),
                                      (row + "\n" + row, "duplicate requirement ID"),
                                      (row.replace("R01", "R99", 1), "invalid requirement ID")):
            with self.subTest(expected=expected):
                path.write_text(original.replace(row, replacement), encoding="utf-8")
                self.assertTrue(any(expected in error for error in validate(self.root)))

    def test_coverage_rejects_invalid_owners(self):
        path = self.root / "docs/prompts/FULL_COVERAGE.md"
        original = path.read_text(encoding="utf-8")
        row = next(line for line in original.splitlines() if line.startswith("| R01 |"))
        cells = row.split("|")
        for owners in ("", "0", "45", "55–56", "62", "65", "68", "5–4", "1, 1", "1–3, 2", "²", "9" * 5000, "stage 5"):
            with self.subTest(owners=owners[:20]):
                cells[3] = " " + owners + " "
                path.write_text(original.replace(row, "|".join(cells)), encoding="utf-8")
                self.assertTrue(any("invalid or duplicate owner stages" in error for error in validate(self.root)))

    def test_coverage_accepts_owner_ranges(self):
        path = self.root / "docs/prompts/FULL_COVERAGE.md"
        original = path.read_text(encoding="utf-8")
        row = next(line for line in original.splitlines() if line.startswith("| X01 |"))
        cells = row.split("|")
        cells[3] = " 1-3/5/44, 56–61, 64, 66–67 "
        path.write_text(original.replace(row, "|".join(cells)), encoding="utf-8")
        self.assertEqual(validate(self.root), [])

    def test_future_feature_inventory_requires_rows_not_mentions(self):
        path = self.root / "docs/feature-coverage.md"
        path.write_text("Mentioned requirements: " + ", ".join(sorted(COVERAGE_IDS)), encoding="utf-8")
        self.assertTrue(any("missing requirement rows" in error for error in validate(self.root)))
        rows = "\n".join(f"| {row_id} | pending |" for row_id in sorted(COVERAGE_IDS))
        path.write_text(rows.replace("| R01 |", "| R01.tmp116 |"), encoding="utf-8")
        self.assertEqual(validate(self.root), [])
        path.write_text(rows.replace("| R01 |", "| R99 |"), encoding="utf-8")
        self.assertTrue(any("invalid requirement row" in error for error in validate(self.root)))

    def test_pdf_anchor_bounds_and_syntax(self):
        path = self.root / "docs/reference/README.md"
        original = path.read_text(encoding="utf-8")
        manifest = json.loads((self.root / "docs/reference/manifest.json").read_text(encoding="utf-8"))
        document = manifest["documents"][0]
        target = "../../" + document["path"]
        for page in ("0", str(document["page_count"] + 1), "-1", "²", "9" * 5000, "one", "1&page=2"):
            with self.subTest(page=page[:20]):
                path.write_text(original + f"\n[Page]({target}#page={page})\n", encoding="utf-8")
                self.assertTrue(any("invalid PDF page anchor" in error for error in validate(self.root)))
        path.write_text(original + f"\n[Page]({target}#page={document['page_count']})\n", encoding="utf-8")
        self.assertEqual(validate(self.root), [])
        path.write_text(original + f"\n[Page]({target}#zoom=100&page=1)\n", encoding="utf-8")
        self.assertEqual(validate(self.root), [])

    def test_pdf_anchor_requires_manifest_entry(self):
        (self.root / "docs/reference/unpinned.pdf").touch()
        with (self.root / "docs/reference/README.md").open("a", encoding="utf-8") as output:
            output.write("\n[Unknown PDF](unpinned.pdf#page=1)\n")
        self.assertTrue(any("invalid PDF page anchor" in error for error in validate(self.root)))

    def test_reference_page_metadata_errors_are_diagnostic(self):
        path = self.root / "docs/reference/manifest.json"
        original = json.loads(path.read_text(encoding="utf-8"))
        for value in (None, [], {"documents": {}}, {"documents": [None]},
                      {"documents": [{"path": "x.pdf", "page_count": True}]}):
            with self.subTest(value=value):
                path.write_text(json.dumps(value), encoding="utf-8")
                self.assertTrue(any("invalid reference page metadata" in error for error in validate(self.root)))
        original["documents"][0]["path"] = "../outside.pdf"
        path.write_text(json.dumps(original), encoding="utf-8")
        self.assertTrue(any("invalid reference page metadata" in error for error in validate(self.root)))

if __name__ == "__main__":
    unittest.main(verbosity=2)
