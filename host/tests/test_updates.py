"""Pairing with the camera board, and signed updates for it, against a simulated board (D3, S11, S12)."""

import contextlib
import hashlib
import io
import json
import os
import socket
import stat
import struct
import tempfile
import threading
import unittest
from pathlib import Path
from unittest import mock

from conq import board, boardlink, cli, updates

try:
    import cryptography  # noqa: F401
    CAN_SIGN = True
except ImportError:
    CAN_SIGN = False


def app_image(project: bytes = b"open-conqueror-camera", version: bytes = b"0.2.0") -> bytes:
    """The start of an ESP-IDF app image, and some code."""
    return (b"\xe9" + bytes(31) + bytes.fromhex("3254cdab") + bytes(12) + version.ljust(32, b"\0")
            + project.ljust(32, b"\0") + bytes(range(256)) * 200)


def unsigned_package(number: int = 5) -> bytes:
    image = app_image()
    return updates.header(image, number, "0.2.0") + bytes(64) + image


class FakeNetworkBoard:
    """Answers on a real local connection, like firmware/camera."""

    def __init__(self, key: bytes, refuse: int = 0, after_restart: str = "new", accept_anyone: bool = False) -> None:
        self.key, self.refuse, self.after_restart = key, refuse, after_restart
        self.accept_anyone = accept_anyone
        self.slot, self.number, self.received = 0, 0, b""
        self.listener = socket.create_server(("127.0.0.1", 0))
        self.address = f"127.0.0.1:{self.listener.getsockname()[1]}"
        self.thread = threading.Thread(target=self.run, daemon=True)
        self.thread.start()

    def close(self) -> None:
        self.listener.close()

    def run(self) -> None:
        while True:
            try:
                client, _ = self.listener.accept()
            except OSError:
                return
            with client, contextlib.suppress(OSError), client.makefile("rwb") as line:
                self.serve(line)

    def message(self, line) -> bytes:
        body = b""
        while not body.endswith(b"}"):
            byte = line.read(1)
            if not byte:
                raise OSError
            body += byte
        return body

    def say(self, line, text: str) -> None:
        line.write(text.encode() + b"\n")
        line.flush()

    def serve(self, line) -> None:
        mine = os.urandom(16)
        self.say(line, f"{{A,{mine.hex()}}}")
        theirs, proof = self.message(line).decode()[3:-1].split(",")
        computers = bytes.fromhex(theirs)
        if not self.accept_anyone and proof != boardlink.proof(self.key, "computer", mine, computers):
            self.say(line, "{E,3}")
            return
        self.say(line, f"{{A,1,{boardlink.proof(self.key, 'board', mine, computers)}}}")
        while True:
            message = self.message(line)
            if message == b"{V}":
                self.say(line, "{V,0.2.0,abc1234,2}")
            elif message == b"{B}":
                self.say(line, f"{{B,{self.slot},0,{self.number},1}}")
            elif message == b"{F}":
                start = line.read(updates.START_BYTES)
                self.say(line, f"{{F,{self.refuse}}}")
                if self.refuse:
                    return
                length, = struct.unpack_from("<I", start, 12)
                self.received = start + line.read(length)
                self.say(line, "{F,0}")
                if self.after_restart == "new":
                    self.slot, self.number = 1, struct.unpack_from("<I", start, 8)[0]
                return


class Folder(unittest.TestCase):
    """Keeps the keys in a temporary folder."""

    def setUp(self) -> None:
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.folder = Path(temporary.name)
        patch = mock.patch.dict(os.environ, {"CONQ_KEYS": str(self.folder / "keys")})
        patch.start()
        self.addCleanup(patch.stop)

    def conq(self, *words: str) -> tuple[int, dict]:
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = cli.main(["board", *words, "--json"])
        return code, json.loads(out.getvalue())


class Connecting(Folder):
    def board(self, **options) -> tuple[FakeNetworkBoard, updates.Paired]:
        paired = updates.Paired.new()
        fake = FakeNetworkBoard(paired.link_key, **options)
        self.addCleanup(fake.close)
        paired.address = fake.address
        return fake, paired

    def test_both_sides_prove_themselves(self) -> None:
        _, paired = self.board()
        with boardlink.Connection(paired) as connection:
            self.assertEqual(boardlink.status(connection)["version"], "0.2.0")

    def test_an_unpaired_computer_is_told_to_pair(self) -> None:
        _, paired = self.board()
        with self.assertRaisesRegex(board.BoardError, "isn't paired"):
            boardlink.Connection(updates.Paired(bytes(32), paired.address))

    def test_a_false_board_is_noticed(self) -> None:
        _, paired = self.board(accept_anyone=True)
        paired.link_key = bytes(32)
        with self.assertRaisesRegex(board.BoardError, "isn't the camera board paired"):
            boardlink.Connection(paired)

    def test_installs_and_waits_for_the_new_version(self) -> None:
        fake, paired = self.board()
        package = updates.read_package(unsigned_package())
        with mock.patch.object(boardlink.time, "sleep"):
            result = boardlink.update(paired, package, restart_s=10)
        self.assertEqual(fake.received, package.data)
        self.assertEqual((result["before"]["slot"], result["after"]["slot"]), (0, 1))

    def test_says_when_the_board_went_back(self) -> None:
        _, paired = self.board(after_restart="old")
        with self.assertRaisesRegex(board.BoardError, "still runs the version before"):
            boardlink.update(paired, updates.read_package(unsigned_package()), restart_s=1.5)

    def test_says_why_the_board_refused(self) -> None:
        fake, paired = self.board(refuse=3)
        with self.assertRaisesRegex(board.BoardError, "isn't signed"):
            boardlink.update(paired, updates.read_package(unsigned_package()))
        self.assertEqual(fake.received, b"")

    def test_the_status_command(self) -> None:
        _, paired = self.board()
        paired.save()
        code, data = self.conq("status")
        self.assertEqual((code, data["slot"], data["update_number"]), (0, 0, 0))


class Packages(Folder):
    def test_the_header_is_as_the_firmware_reads_it(self) -> None:
        image = app_image()
        start = updates.header(image, 0x01020304, "0.2.0")
        self.assertEqual(len(start), 128)
        self.assertEqual(start[:12], b"OCPK\x01\x01\x01\x00\x04\x03\x02\x01")
        self.assertEqual(start[12:16], len(image).to_bytes(4, "little"))
        self.assertEqual(start[16:48], hashlib.sha256(image).digest())
        self.assertEqual(start[48:], b"0.2.0".ljust(80, b"\0"))

    def test_only_our_firmware_can_be_signed(self) -> None:
        self.assertEqual(updates.firmware_version(app_image()), "0.2.0")
        for image in (b"", b"\xff" * 1000, app_image(project=b"another"),
                      app_image(version=b"\x1b[2J0.2.0"), app_image(version=b"\xff"), app_image() + bytes(updates.SLOT_BYTES)):
            with self.assertRaises(updates.UpdateError):
                updates.firmware_version(image)

    def test_a_damaged_package_is_not_sent(self) -> None:
        good = unsigned_package()
        self.assertEqual(updates.read_package(good).number, 5)
        for bad in (b"", good[:100], good[:-1], good[:-1] + b"!", b"XXXX" + good[4:], good[:5] + b"\x02" + good[6:]):
            with self.assertRaises(updates.UpdateError):
                updates.read_package(bad)

    def test_a_missing_file_is_no_crash(self) -> None:
        code, data = self.conq("update", str(self.folder / "none.update"))
        self.assertEqual((code, data["ok"]), (2, False))


@unittest.skipUnless(CAN_SIGN, 'needs the signing extra: pip install -e "host[signing]"')
class Signing(Folder):
    def test_signs_with_a_protected_key(self) -> None:
        from cryptography.exceptions import InvalidSignature
        from cryptography.hazmat.primitives import hashes
        from cryptography.hazmat.primitives.asymmetric import ec, utils

        image = self.folder / "open-conqueror-camera.bin"
        image.write_bytes(app_image())
        with mock.patch.dict(os.environ, {"CONQ_KEY_PASSPHRASE": "correct horse"}):
            code, made = self.conq("key")
            self.assertEqual(code, 0)
            code, signed = self.conq("sign", str(image))
            self.assertEqual((code, signed["version"]), (0, "0.2.0"))
            self.assertEqual(self.conq("key")[0], 2)  # never replaces a key
        data = Path(signed["file"]).read_bytes()
        key = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), bytes.fromhex(made["public_key"]))
        r, s = (int.from_bytes(data[at:at + 32], "big") for at in (128, 160))
        signature = utils.encode_dss_signature(r, s)
        key.verify(signature, data[:128], ec.ECDSA(hashes.SHA256()))
        with self.assertRaises(InvalidSignature):
            key.verify(signature, b"X" + data[1:128], ec.ECDSA(hashes.SHA256()))
        with mock.patch.dict(os.environ, {"CONQ_KEY_PASSPHRASE": "wrong"}):
            self.assertEqual(self.conq("sign", str(image))[0], 2)

    @unittest.skipIf(os.name == "nt", "Windows protects the user's folder instead")
    def test_only_this_user_can_read_the_secrets(self) -> None:
        updates.create_key("")
        updates.Paired.new().save()
        for path in (updates.private_key_path(), updates.Paired.path()):
            self.assertEqual(stat.S_IMODE(path.stat().st_mode), 0o600)


class FakeUsbBoard:
    """The settings messages over USB."""

    def __init__(self, joined: bool = True) -> None:
        self.joined, self.sent, self.out = joined, [], b""

    def __enter__(self):
        return self

    def __exit__(self, *_):
        return None

    def reset_input_buffer(self) -> None:
        self.out = b""

    def write(self, data: bytes) -> None:
        self.sent.append(data)
        self.out += {b"V": b"{V,0.1.0-dev,abc1234,2}\n", b"K": b"{K,0}\n", b"W": b"{W,0}\n",
                     b"N": b"{N,2,192.168.1.20,-50,0}\n" if self.joined else b"{N,1,0.0.0.0,0,201}\n"}[data[1:2]]

    def read(self, size: int) -> bytes:
        data, self.out = self.out[:size], self.out[size:]
        return data


class PairingOverUsb(Folder):
    def setUp(self) -> None:
        super().setUp()
        updates.write_private(updates.public_key_path(), b"04" + b"ab" * 64)

    def pair(self, fake: FakeUsbBoard, *words: str) -> tuple[int, dict]:
        with mock.patch("conq.boardcli.serial.Serial", return_value=fake), \
                mock.patch.dict(os.environ, {"CONQ_WIFI_PASSWORD": "pass,{word}"}), \
                mock.patch("conq.boardcli.JOIN_S", 0.0):
            return self.conq("pair", "--port", "x", *words)

    def test_gives_the_board_its_keys_and_network(self) -> None:
        fake = FakeUsbBoard()
        code, data = self.pair(fake, "--wifi", "Hütte 1")
        self.assertEqual((code, data["network"]["address"]), (0, "192.168.1.20"))
        paired = updates.Paired.load()
        assert paired is not None
        self.assertEqual(paired.address, "192.168.1.20")
        self.assertIn(b"{K," + paired.link_key.hex().encode() + b",04" + b"ab" * 64 + b"}", fake.sent)
        self.assertIn(b"{W," + "Hütte 1".encode().hex().encode() + b"," + b"pass,{word}".hex().encode() + b"}", fake.sent)
        self.assertNotIn("pass,{word}", json.dumps(data))
        again = FakeUsbBoard()
        self.pair(again, "--wifi-off")
        self.assertIn(b"{W,,}", again.sent)
        self.assertEqual(updates.Paired.load().link_key, paired.link_key)

    def test_says_when_the_board_cannot_join(self) -> None:
        code, data = self.pair(FakeUsbBoard(joined=False), "--wifi", "home")
        self.assertEqual((code, data["network"]["reason"]), (1, 201))

    def test_refuses_what_wifi_cannot_have(self) -> None:
        camera = board.CameraBoard(FakeUsbBoard())
        for name, password in (("x" * 33, "12345678"), ("home", ""), ("home", "1234567"), ("home", "1" * 64)):
            with self.assertRaises(ValueError):
                camera.set_wifi(name, password)


if __name__ == "__main__":
    unittest.main()
