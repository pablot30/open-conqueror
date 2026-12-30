"""Our camera board's messages and photos, against a simulated board."""

import contextlib
import io
import json
import tempfile
import unittest
import zlib
from pathlib import Path
from unittest import mock

from conq import board, cli

JPEG = b"\xff\xd8" + bytes(range(256)) * 20 + b"{V}\xff\xd9"  # braces inside a photo mean nothing


class FakeBoard:
    """Answers like firmware/camera."""

    def __init__(self, photo: bytes = JPEG, camera_error: int = 0, starting: int = 0, damage: bool = False, uptimes=()) -> None:
        self.photo, self.camera_error, self.damage = photo, camera_error, damage
        self.starting = starting  # how many times it answers "still starting"
        self.uptimes = list(uptimes)
        self.uptime = 1000
        self.out = b""

    def __enter__(self):
        return self

    def __exit__(self, *_):
        return None

    def reset_input_buffer(self) -> None:
        self.out = b""

    def write(self, data: bytes) -> None:
        if data == b"{V}":
            self.out += b"\r\nnoise{V,0.1.0-dev,abc1234,1}\n"
        elif data == b"{I}":
            self.uptime = self.uptimes.pop(0) if self.uptimes else self.uptime + 100
            error = -1 if self.starting else self.camera_error
            self.starting = max(0, self.starting - 1)
            sensor = 0 if error else 0x3660
            self.out += f"{{I,{self.uptime},1,8388608,8388608,{sensor},{error},200000}}\n".encode()
        elif data == b"{P}":
            self.out += f"{{P,{len(self.photo)},{zlib.crc32(self.photo):08x}}}\n".encode()
            self.out += self.photo[:-1] + b"\x00" if self.damage else self.photo
        else:
            self.out += b"{E,1}\n"

    def read(self, count: int) -> bytes:
        data, self.out = self.out[:count], self.out[count:]
        return data


class BoardTests(unittest.TestCase):
    def test_version_and_info(self) -> None:
        camera = board.CameraBoard(FakeBoard())
        self.assertEqual(camera.version(), {"version": "0.1.0-dev", "commit": "abc1234", "protocol": 1})
        info = camera.info()
        self.assertEqual(info.to_dict()["sensor"], "OV3660")
        self.assertIn("8 MB of PSRAM", info.describe())

    def test_control_characters_never_reach_the_terminal(self) -> None:
        fake = FakeBoard()
        write = fake.write

        def hostile_version(data: bytes) -> None:
            if data == b"{V}":
                fake.out += b"{V,0.1\x1b[2J,abc\x07\x7f1234,1}\n"
            else:
                write(data)

        fake.write = hostile_version
        out = io.StringIO()
        with tempfile.TemporaryDirectory() as folder, mock.patch("conq.cli.serial.Serial", return_value=fake), \
                contextlib.redirect_stdout(out):
            cli.main(["photo", "--port", "X", "--out", str(Path(folder) / "p.jpg")])
        text = out.getvalue()
        self.assertFalse(any(not c.isprintable() and c != "\n" for c in text), repr(text))
        self.assertIn("0.1\\x1b[2J (abc\\x07\\x7f1234)", text)

    def test_photo_arrives_whole(self) -> None:
        self.assertEqual(board.CameraBoard(FakeBoard()).photo(), JPEG)

    def test_damaged_or_missing_photo_is_refused(self) -> None:
        for fake, reason in ((FakeBoard(damage=True), "damaged"), (FakeBoard(photo=b""), "couldn't take"),
                             (FakeBoard(photo=b"not a photo"), "isn't a JPEG")):
            with self.subTest(reason=reason), self.assertRaisesRegex(board.BoardError, reason):
                board.CameraBoard(fake).photo()

    def test_unknown_request_and_silence(self) -> None:
        with self.assertRaisesRegex(board.BoardError, "doesn't know"):
            board.CameraBoard(FakeBoard()).ask("X")
        silent = mock.Mock()
        silent.read.return_value = b""
        with self.assertRaisesRegex(board.BoardError, "doesn't answer"):
            board.CameraBoard(silent).ask("V", 0.05)


class PhotoCommandTests(unittest.TestCase):
    def run_photo(self, fake: FakeBoard, *extra: str) -> tuple[int, dict, bytes | None]:
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "p.jpg"
            out = io.StringIO()
            with mock.patch("conq.cli.serial.Serial", return_value=fake), contextlib.redirect_stdout(out):
                code = cli.main(["photo", "--port", "X", "--json", "--out", str(path), *extra])
            return code, json.loads(out.getvalue()), path.read_bytes() if path.exists() else None

    def test_saves_a_photo(self) -> None:
        code, data, saved = self.run_photo(FakeBoard())
        self.assertEqual((code, saved, data["photos"]), (0, JPEG, 1))

    def test_waits_for_the_camera_to_start(self) -> None:
        code, _, saved = self.run_photo(FakeBoard(starting=1))
        self.assertEqual((code, saved), (0, JPEG))

    def test_a_restart_fails_the_run(self) -> None:
        code, data, _ = self.run_photo(FakeBoard(uptimes=[5000, 300]))
        self.assertEqual((code, data["restarts"]), (1, 1))

    def test_no_camera_saves_nothing(self) -> None:
        code, data, saved = self.run_photo(FakeBoard(camera_error=0x105))
        self.assertEqual((code, saved), (1, None))
        self.assertFalse(data["ok"])


if __name__ == "__main__":
    unittest.main()
