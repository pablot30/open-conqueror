"""Unit tests for scripts/changelogs.py, on a small made-up repo."""

import shutil
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import changelogs  # noqa: E402

GYRO = "firmware/uno/devices/gyro"
ENTRY = "## {}, 2026-12-30\n\n- **What:** a\n- **Why:** b\n- **Robot test:** not yet\n\n"


class ChangelogTests(unittest.TestCase):
    def setUp(self) -> None:
        self.root = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.root)

    def write(self, name: str, text: str) -> None:
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def unit(self, version: str, text: str | None) -> list[str]:
        if text is not None:
            self.write(f"{GYRO}/CHANGELOG.md", text)
        return changelogs.unit_problems(self.root, [{"firmware": "uno", "path": GYRO, "version": version}])

    def test_complete_entry_passes(self) -> None:
        self.assertEqual(self.unit("0.2.0", "# Changelog\n\n" + ENTRY.format("0.2.0") + ENTRY.format("0.1.0")
                                   + "## Decisions\n\nNone.\n"), [])

    def test_new_version_without_entry(self) -> None:
        self.assertEqual(self.unit("0.2.0", ENTRY.format("0.1.0")),
                         [f"{GYRO}/CHANGELOG.md: its first entry should be version 0.2.0"])

    def test_missing_file(self) -> None:
        self.assertEqual(self.unit("0.1.0", None), [f"{GYRO}/CHANGELOG.md is missing"])

    def test_empty_field_and_decisions_dont_count(self) -> None:
        text = "## 0.1.0\n\n- **What:** a\n- **Why:**\n\n## Decisions\n\n- **Robot test:** elsewhere\n"
        self.assertEqual(self.unit("0.1.0", text), [f"{GYRO}/CHANGELOG.md: 0.1.0 doesn't say: Why, Robot test"])

    def test_dongle_units_use_the_components_changelog(self) -> None:
        unit = {"firmware": "dongle", "path": "firmware/dongle/services/relay", "version": "0.1.0"}
        self.assertEqual(changelogs.unit_problems(self.root, [unit]), [])

    def test_component_code_needs_a_changelog_change(self) -> None:
        self.write("host/pyproject.toml", '[project]\nversion = "0.1.0.dev0"\n')
        self.write("host/CHANGELOG.md", "## 0.1.0.dev0, in development\n\n- first\n")
        self.write("firmware/uno/VERSION", "0.1.0\n")  # the UNO has no changelog of its own
        warning = ["host/CHANGELOG.md: the code changed, but the changelog didn't"]
        self.assertEqual(changelogs.component_problems(self.root, ["host/src/conq/cli.py"]), warning)
        self.assertEqual(changelogs.component_problems(self.root, ["host/src/conq/cli.py", "host/CHANGELOG.md"]), [])
        self.assertEqual(changelogs.component_problems(self.root, ["host/tests/test_cli.py", "host/pyproject.toml"]), [])

    def test_component_firmware(self) -> None:
        self.write("firmware/camera/VERSION", "0.1.0-dev\n")
        self.assertEqual(changelogs.component_problems(self.root, []), ["firmware/camera/CHANGELOG.md is missing"])
        self.write("firmware/camera/CHANGELOG.md", "## 0.1.0-dev\n")
        self.assertEqual(changelogs.component_problems(self.root, ["firmware/camera/README.md"]), [])
        self.assertEqual(changelogs.component_problems(self.root, ["firmware/camera/main/main.c"]),
                         ["firmware/camera/CHANGELOG.md: the code changed, but the changelog didn't"])


if __name__ == "__main__":
    unittest.main()
