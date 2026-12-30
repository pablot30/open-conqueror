"""The camera board's build: one image from the parts ESP-IDF makes."""

import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import dev  # noqa: E402


class MergeTests(unittest.TestCase):
    def merge(self, parts: dict[str, bytes]) -> bytes:
        with tempfile.TemporaryDirectory() as name:
            folder = Path(name)
            for offset, content in parts.items():
                (folder / f"{offset}.bin").write_bytes(content)
            (folder / "flasher_args.json").write_text(
                json.dumps({"flash_files": {o: f"{o}.bin" for o in parts}}), encoding="utf-8")
            return dev.merge_images(folder, "all.bin").read_bytes()

    def test_parts_land_at_their_address(self) -> None:
        # Sorted by address, not by name: 0x10 comes after 0x8.
        self.assertEqual(self.merge({"0x10": b"app", "0x0": b"boot", "0x8": b"table"}),
                         b"boot\xff\xff\xff\xfftable\xff\xff\xffapp")

    def test_overlapping_parts_are_refused(self) -> None:
        with self.assertRaises(ValueError):
            self.merge({"0x0": b"too long", "0x4": b"x"})


if __name__ == "__main__":
    unittest.main()
