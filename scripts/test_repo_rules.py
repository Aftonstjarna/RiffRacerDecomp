#!/usr/bin/env python3
"""Unit tests for RiffRacerDecomp repository rule checks."""
from __future__ import annotations

from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_repo_rules as rules


def _write(base: Path, rel: str, content: str) -> Path:
    path = base / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(content, encoding="utf-8")
    return path


class DecompRepoRulesTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_all_checks(self) -> None:
        _write(self.root, "AGENTS.md", "# Decomp\n")
        _write(self.root, "README.md", "[License](LICENSE)\n")
        _write(self.root, "LICENSE", "MIT\n")
        self.assertEqual(rules.run_all_checks(self.root), [])

        _write(self.root, "AGENTS.md", "See `" + "/" + "home/alice/orig`\n")
        self.assertTrue(rules.check_root_docs_no_personal_paths(self.root))
        _write(self.root, "HANDOFF.md", "# Stale\n")
        _write(self.root, "docs/previous-workspace-readme.md", "# Old\n")
        self.assertEqual(len(rules.check_no_stale_handoffs(self.root)), 2)
        _write(self.root, "Decomp/Game.exe", "MZ")
        self.assertTrue(rules.check_no_game_binaries(self.root))
        _write(self.root, "README.md", "[Missing](NOPE.md)\n")
        self.assertTrue(rules.check_root_markdown_links(self.root))


if __name__ == "__main__":
    unittest.main()
