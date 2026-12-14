#!/usr/bin/env python3
"""Mechanical enforcement checks for RiffRacerDecomp repository invariants."""
from __future__ import annotations

import argparse
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]

SKIP_DIRS = {".git", "build", "dist", "__pycache__"}

FORBIDDEN_BINARIES = {
    "Game.exe",
    "Parse.dll",
    "ParseOctane.dll",
    "Parse.NetFx45.dll",
    "steam_api.dll",
}

PERSONAL_PATH_RE = re.compile(
    "(/" + "home/[a-zA-Z0-9._-]+|/var/" + "home/[a-zA-Z0-9._-]+|/tmp/" + "opencode|C:\\\\\\\\Users\\\\\\\\|C:\\\\Users\\\\)"
)
LINK_RE = re.compile(r"\[[^\]]+\]\(([^)#?\s]+)(?:#[^)\s]*)?\)")


def check_root_docs_no_personal_paths(root: Path) -> list[str]:
    errors: list[str] = []
    for rel in ("README.md",):
        path = root / rel
        if not path.is_file():
            continue
        text = path.read_text(encoding="utf-8", errors="ignore")
        for lineno, line in enumerate(text.splitlines(), 1):
            if PERSONAL_PATH_RE.search(line):
                errors.append(f"{rel}:{lineno}: personal local path detected")
    return errors


def check_no_stale_handoffs(root: Path) -> list[str]:
    errors: list[str] = []
    for path in sorted(root.iterdir()):
        if path.is_file() and (path.name.startswith("HANDOFF") or path.name.startswith("STATUS")) and path.suffix == ".md":
            errors.append(f"{path.name}: stale handoff Markdown file must not be kept in repo root")
    if (root / "docs" / "previous-workspace-readme.md").exists():
        errors.append("docs/previous-workspace-readme.md: obsolete workspace README must not be kept")
    if (root / "AGENTS.md").exists():
        errors.append("AGENTS.md: keep shared agent guidance outside the repository")
    return errors


def check_no_game_binaries(root: Path) -> list[str]:
    errors: list[str] = []
    for path in sorted(root.rglob("*")):
        rel = path.relative_to(root)
        if any(part in SKIP_DIRS for part in rel.parts):
            continue
        if path.is_file() and path.name in FORBIDDEN_BINARIES:
            errors.append(f"{rel.as_posix()}: copyrighted game binary is forbidden in repository")
    return errors


def check_root_markdown_links(root: Path) -> list[str]:
    errors: list[str] = []
    for rel in ("README.md",):
        path = root / rel
        if not path.is_file():
            continue
        text = path.read_text(encoding="utf-8", errors="ignore")
        for match in LINK_RE.finditer(text):
            target = match.group(1)
            if "://" in target or target.startswith("mailto:"):
                continue
            resolved = (path.parent / target).resolve()
            if not resolved.exists():
                errors.append(f"{rel}: broken relative markdown link '{target}'")
    return errors


def run_all_checks(root: Path) -> list[str]:
    errors: list[str] = []
    errors.extend(check_root_docs_no_personal_paths(root))
    errors.extend(check_no_stale_handoffs(root))
    errors.extend(check_no_game_binaries(root))
    errors.extend(check_root_markdown_links(root))
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    args = parser.parse_args()
    errors = run_all_checks(args.root.resolve())
    if errors:
        for err in errors:
            print(f"ERROR: {err}", file=sys.stderr)
        return 1
    print("All repo rule checks passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
