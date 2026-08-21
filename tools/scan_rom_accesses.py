#!/usr/bin/env python3
"""Inventory runtime cartridge/ROM accesses in the OpenXG2 N64 recomp.

This deliberately uses only the Python standard library so it can run in the
same clean environments used for recovery checks. The output is source-based:
it records matching lines and a conservative classification, but does not
pretend that a textual match proves an execution path.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
from dataclasses import asdict, dataclass
from pathlib import Path


SCHEMA = "openxg2.rom-access-inventory.v1"
SOURCE_ROOTS = (
    Path("app"),
    Path("N64ModernRuntime/librecomp/include"),
    Path("N64ModernRuntime/librecomp/src"),
    Path("RecompOutput"),
)
IGNORED_PARTS = {"build", "build32", "build64", "thirdparty", ".git"}
IGNORED_SUFFIXES = {".bak", ".orig", ".i64", ".pdb"}


PATTERNS: tuple[tuple[str, re.Pattern[str]], ...] = (
    ("get_rom", re.compile(r"\brecomp::get_rom\s*\(")),
    ("set_rom_contents", re.compile(r"\brecomp::set_rom_contents\s*\(")),
    ("is_rom_loaded", re.compile(r"\brecomp::is_rom_loaded\s*\(")),
    ("do_rom_read", re.compile(r"\b(?:recomp::)?do_rom_read\s*\(")),
    ("do_rom_pio", re.compile(r"\b(?:recomp::)?do_rom_pio\s*\(")),
    ("rom_vector_access", re.compile(r"\brom\s*\.\s*data\s*\(|\bromspan\s*\[")),
    ("rom_base_arithmetic", re.compile(r"\brom_base\b")),
    ("rom_file_load", re.compile(r"(?:xg2\.z64|stored_filename\s*\(|read_(?:all|file)\s*\([^\n]*rom)")),
)


@dataclass(frozen=True)
class Access:
    path: str
    line: int
    kind: str
    text: str
    classification: str
    execution_notes: str


def is_source_file(path: Path) -> bool:
    if path.suffix.lower() in IGNORED_SUFFIXES:
        return False
    return path.suffix.lower() in {".c", ".cc", ".cpp", ".cxx", ".h", ".hpp", ".inl"}


def iter_sources(root: Path):
    for source_root in SOURCE_ROOTS:
        absolute = root / source_root
        if not absolute.exists():
            continue
        for path in sorted(absolute.rglob("*")):
            if not path.is_file() or not is_source_file(path):
                continue
            relative_parts = set(path.relative_to(root).parts)
            if relative_parts & IGNORED_PARTS:
                continue
            yield path


def classify(path: str, line: int, kind: str, text: str) -> tuple[str, str]:
    if path == "app/main.cpp" and 2750 <= line <= 2790:
        return "diagnostics-only", "B1 header inspection; must not enable ROM fallback."
    if path.endswith("/mods.cpp") or path == "N64ModernRuntime/librecomp/src/mods.cpp":
        return "runtime-conditional", "Mod validation/patching path; audit whether it executes in the no-mod build."
    if path == "N64ModernRuntime/librecomp/include/librecomp/game.hpp":
        return "runtime-api", "Public runtime declaration; implementation/use is classified separately."
    if path == "N64ModernRuntime/librecomp/src/pi.cpp":
        return "runtime-critical", "PI DMA/PIO cartridge service used by recompiled code."
    if path == "N64ModernRuntime/librecomp/src/recomp.cpp":
        return "runtime-critical", "ROM lifecycle or PI initialization boundary."
    if path == "app/main.cpp" and line >= 3680:
        return "runtime-critical", "Application startup or ROM-backed initialization."
    if path == "app/main.cpp":
        return "runtime-critical", "Game-specific PI/asset bridge or decompression path."
    if kind in {"rom_base_arithmetic", "do_rom_read", "do_rom_pio"}:
        return "runtime-api", "Address/API plumbing; follow the caller before treating as a data read."
    return "needs-review", "Textual match requires caller and execution-path review."


def collect(root: Path) -> list[Access]:
    matches: list[Access] = []
    for path in iter_sources(root):
        relative = path.relative_to(root).as_posix()
        try:
            lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
        except OSError as exc:
            print(f"warning: cannot read {relative}: {exc}", file=sys.stderr)
            continue
        for line_number, line in enumerate(lines, 1):
            kinds = [kind for kind, pattern in PATTERNS if pattern.search(line)]
            for kind in kinds:
                classification, notes = classify(relative, line_number, kind, line.strip())
                matches.append(Access(relative, line_number, kind, line.strip(), classification, notes))
    return sorted(matches, key=lambda item: (item.path, item.line, item.kind))


def inventory(root: Path) -> dict:
    accesses = [asdict(item) for item in collect(root)]
    payload = {
        "schema": SCHEMA,
        "repository_root": str(root),
        "source_roots": [path.as_posix() for path in SOURCE_ROOTS],
        "ignored_parts": sorted(IGNORED_PARTS),
        "accesses": accesses,
    }
    encoded = json.dumps(payload, indent=2, sort_keys=True).encode("utf-8")
    payload["inventory_sha256"] = hashlib.sha256(encoded).hexdigest()
    return payload


def markdown_report(data: dict) -> str:
    accesses = data["accesses"]
    counts: dict[str, int] = {}
    for item in accesses:
        counts[item["classification"]] = counts.get(item["classification"], 0) + 1
    lines = [
        "# OpenXG2 ROM Access Audit",
        "",
        "Generated by `tools/scan_rom_accesses.py`; this is a static inventory, not proof that every match executes.",
        "",
        f"- Schema: `{data['schema']}`",
        f"- Access matches: `{len(accesses)}`",
        f"- Classification counts: `{json.dumps(counts, sort_keys=True)}`",
        "",
        "## Runtime Boundary",
        "",
        "The current inventory identifies direct game-hook reads in `app/main.cpp`, the librecomp PI DMA/PIO implementation, ROM lifecycle code, and mod patching code. The provider implementation must replace runtime-critical reads and must explicitly reject unresolved paths in no-ROM mode.",
        "",
        "## Matches",
        "",
        "| Source | Line | Kind | Classification | Evidence/next action |",
        "| --- | ---: | --- | --- | --- |",
    ]
    for item in accesses:
        text = item["text"].replace("|", "\\|")
        lines.append(f"| `{item['path']}` | {item['line']} | `{item['kind']}` | `{item['classification']}` | {item['execution_notes']} `{text}` |")
    lines += [
        "",
        "## Rules",
        "",
        "1. `runtime-critical` entries require provider integration or a documented no-ROM rejection.",
        "2. `runtime-conditional` entries require a call-path check before cache mode is declared complete.",
        "3. `diagnostics-only` entries cannot be used as a runtime data source.",
        "4. New matches must be classified before the inventory check can pass.",
    ]
    return "\n".join(lines) + "\n"


def canonical_json(data: dict) -> str:
    return json.dumps(data, indent=2, sort_keys=True) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--inventory", type=Path, default=Path("analysis/rom_access_inventory.json"))
    parser.add_argument("--report", type=Path, default=Path("docs/superpowers/progress/2026-08-21-rom-access-audit.md"))
    parser.add_argument("--write", action="store_true", help="write the inventory and review report")
    parser.add_argument("--check", action="store_true", help="fail if the checked-in inventory is stale")
    args = parser.parse_args()

    root = args.root.resolve()
    data = inventory(root)
    generated_json = canonical_json(data)
    inventory_path = args.inventory if args.inventory.is_absolute() else root / args.inventory
    report_path = args.report if args.report.is_absolute() else root / args.report

    if args.check:
        if not inventory_path.exists():
            print(f"inventory missing: {inventory_path}", file=sys.stderr)
            return 2
        if inventory_path.read_text(encoding="utf-8") != generated_json:
            print(f"inventory stale: {inventory_path}", file=sys.stderr)
            return 1
        print(f"ROM access inventory is current ({len(data['accesses'])} matches)")
        return 0

    if not args.write:
        print(generated_json, end="")
        return 0

    inventory_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.parent.mkdir(parents=True, exist_ok=True)
    inventory_path.write_text(generated_json, encoding="utf-8", newline="\n")
    report_path.write_text(markdown_report(data), encoding="utf-8", newline="\n")
    print(f"wrote {inventory_path}")
    print(f"wrote {report_path}")
    print(f"recorded {len(data['accesses'])} source matches")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
