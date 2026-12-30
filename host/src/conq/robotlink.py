"""The robot through our own firmware on the camera board: --port board.

The computer has to be paired with the board first (conq board pair). Every
message carries a proof, so nobody else on the network can drive the robot or
change what it's told. The format is in firmware/camera/services/bridge/. The
board sends a beat 10 times a second; answering it shows that this computer is
there, and tells the board how old our messages are. If either side hears
nothing for a second the connection is over, and the board stops the robot.
"""

from __future__ import annotations

import hashlib
import hmac
import re
import socket
import time

from . import network
from .board import BoardError, printable
from .boardlink import Connection, split_address
from .updates import Paired

BOARD_TIMEOUT_S = 1.0
MESSAGE = re.compile(rb"\{([^{}]*)\}")
MAX_LINE = 160
TAG = 16


def tag(key: bytes, number: int, text: bytes) -> bytes:
    return hmac.new(key, number.to_bytes(8, "big") + text, hashlib.sha256).hexdigest()[:TAG].encode()


class RobotLink(network.NetworkLink):
    """Reads and writes the UNO's messages like a serial port."""

    late = 0  # of our messages, how many the board dropped because they arrived too late

    def _find(self, port: str) -> tuple[str, int]:
        try:
            paired = Paired.load()
        except ValueError as error:
            raise OSError(str(error)) from error
        if paired is None:
            raise OSError("no camera board is paired with this computer yet. Over USB: conq board pair")
        paired.address = port[len(network.BOARD) + 1:] or paired.address
        if not paired.address:
            raise OSError("the camera board's address isn't known. Pair again, or use --port board:ADDRESS")
        self._paired = paired
        return split_address(paired.address)

    def _hint(self) -> str:
        return "Is the robot switched on, and on the same network as this computer?"

    def _timeout_s(self) -> float:
        return BOARD_TIMEOUT_S

    def _connect(self) -> socket.socket:
        try:
            connection = Connection(self._paired, network.OPEN_TIMEOUT_S)
            try:
                sock, self._to_board, self._to_computer = connection.robot()
            except BaseException:
                connection.close()
                raise
        except BoardError as error:
            raise OSError(str(error)) from error
        self._sent = self._received = 0
        self._beat = 0
        self._late_before = self.late
        self._pending = self._first = b""
        # The first beat shows that the board has the right keys. Without a beat to
        # name, the board would drop whatever we send.
        try:
            deadline = time.monotonic() + BOARD_TIMEOUT_S
            while not self._beat:
                data = sock.recv(256)
                if not data or time.monotonic() > deadline:
                    raise OSError("the camera board didn't open the way to the robot")
                self._first += self._open_messages(data)
        except BaseException:
            sock.close()
            raise
        self._beat_at = time.monotonic()
        return sock

    def _seal(self, data: bytes) -> bytes:
        out = b""
        for body in MESSAGE.findall(data):
            text = str(self._beat).encode() + b"," + body
            out += b"{" + tag(self._to_board, self._sent, text) + b"," + text + b"}"
            self._sent += 1
        return out

    def _split(self, data: bytes) -> bytes:
        before = self._beat
        try:
            out = self._first + self._open_messages(data)
        except OSError as error:
            self._lose(str(error))
            return b""
        self._first = b""
        if self._beat != before:
            self._beat_at = time.monotonic()
            self.write(b"{}")
        elif time.monotonic() - self._beat_at > BOARD_TIMEOUT_S:
            self._lose(f"no beat from the camera board for {BOARD_TIMEOUT_S} s")
        return out

    def _open_messages(self, data: bytes) -> bytes:
        """The UNO's messages in what arrived. Raises OSError if a proof is wrong."""
        out = b""
        self._pending += data
        while (end := self._pending.find(b"}")) >= 0:
            line, self._pending = self._pending[:end], self._pending[end + 1:]
            body = line.partition(b"{")[2]
            text = body[TAG + 1:]
            if body[TAG:TAG + 1] != b"," or not hmac.compare_digest(
                    body[:TAG], tag(self._to_computer, self._received, text)):
                raise OSError("a message didn't come from the camera board, or was changed on the way")
            self._received += 1
            kind, _, rest = text.partition(b",")
            if kind == b"U":
                out += b"{" + printable(rest.decode("ascii", "replace")).encode("ascii", "replace") + b"}"
            elif kind == b"B":
                beat, _, late = rest.partition(b",")
                if not beat.isdigit() or not late.isdigit():
                    raise OSError("the camera board sent a damaged message")
                self._beat, self.late = int(beat), self._late_before + int(late)
        if len(self._pending) > MAX_LINE:
            raise OSError("the camera board sent a message that never ends")
        return out
