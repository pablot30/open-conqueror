"""The paired camera board over the network: who it is, and signed updates.

It connects to one address on the local network, the board's, on TCP port 7310,
and only after pairing over USB. Both sides prove that they hold the key
(firmware/camera/services/pairing/).
"""

from __future__ import annotations

import hashlib
import hmac
import secrets
import socket
import time
from collections.abc import Callable
from typing import Any

from .board import BoardError, printable
from .updates import Package, Paired

PORT = 7310
RESULTS = {1: "it says this isn't an update", 2: "the update is for another board",
           3: "the update isn't signed with the key it trusts", 4: "a newer update is already installed",
           5: "the update is too big", 6: "the update arrived damaged", 7: "its flash failed",
           8: "it has no key to check updates with. Pair it again: conq board pair"}
MAX_LINE = 200
RESTART_S = 90.0


def split_address(address: str) -> tuple[str, int]:
    host, colon, port = address.partition(":")
    if colon and not port.isdecimal():
        raise ValueError(f"{address!r} isn't an address")
    return host, int(port) if colon else PORT


def proof(key: bytes, who: str, boards: bytes, computers: bytes) -> str:
    return hmac.new(key, f"open-conqueror {who} 1".encode() + boards + computers, hashlib.sha256).hexdigest()


def session_key(key: bytes, direction: str, randoms: bytes) -> bytes:
    return hmac.new(key, f"open-conqueror {direction} 1".encode() + randoms, hashlib.sha256).digest()


class Connection:
    """One connection, with both sides proven. Raises BoardError or OSError."""

    def __init__(self, paired: Paired, timeout: float = 5.0) -> None:
        self._randoms = b""
        self._key = paired.link_key
        self._socket = socket.create_connection(split_address(paired.address), timeout)
        try:
            boards = bytes.fromhex(self._expect("A")[0])
            if len(boards) != 16:
                raise ValueError
            computers = secrets.token_bytes(16)
            self._send(f"{{A,{computers.hex()},{proof(paired.link_key, 'computer', boards, computers)}}}")
            answer = self._expect("A")
            if len(answer) != 2 or not hmac.compare_digest(
                    answer[1].encode(), proof(paired.link_key, "board", boards, computers).encode()):
                raise BoardError("Something answered, but it isn't the camera board paired with this computer.")
            self._randoms = boards + computers
        except (IndexError, ValueError) as error:
            self.close()
            raise BoardError("What answers at this address isn't our camera board firmware.") from error
        except BaseException:
            self.close()
            raise

    def __enter__(self) -> Connection:
        return self

    def __exit__(self, *_: Any) -> None:
        self.close()

    def close(self) -> None:
        self._socket.close()

    def _send(self, text: str) -> None:
        self._socket.sendall(text.encode())

    def _expect(self, letter: str, old: str = "") -> list[str]:
        """The next message's fields, if it's the one expected. With `old`, that
        letter is a valid answer too, from older firmware."""
        body: bytes | None = None
        for _ in range(MAX_LINE):
            byte = self._socket.recv(1)
            if not byte:
                raise BoardError("The camera board closed the connection.")
            if byte == b"{":
                body = b""
            elif byte == b"}" and body is not None:
                fields = printable(body.decode("ascii", "replace")).split(",")
                if fields[0] in (letter, old):
                    return fields[1:]
                if fields == ["E", "3"]:
                    raise BoardError("The camera board isn't paired with this computer. "
                                     "Pair it over USB: conq board pair")
                raise BoardError("The camera board gave an unexpected answer.")
            elif body is not None:
                body += byte
        raise BoardError("The camera board gave an unexpected answer.")

    def ask(self, letter: str) -> list[str]:
        self._send(f"{{{letter}}}")
        return self._expect(letter)

    def robot(self) -> tuple[socket.socket, bytes, bytes]:
        """Turns the connection into the way to the robot's UNO (robotlink.py).
        Returns it, with the keys for messages to the board and from it."""
        self._send("{R}")
        if self._expect("R", old="E") != ["0"]:
            raise BoardError("The camera board's firmware is too old to reach the robot. Update it: conq board update")
        return (self._socket, session_key(self._key, "to board", self._randoms),
                session_key(self._key, "to computer", self._randoms))

    def send_update(self, package: Package, progress: Callable[[int, int], None] | None = None) -> None:
        """Returns once the board has checked everything and is about to restart."""
        self._socket.sendall(b"{F}" + package.start)
        self._check(self._expect("F"))
        self._socket.settimeout(30.0)
        data = package.firmware
        for at in range(0, len(data), 16384):
            try:
                self._socket.sendall(data[at:at + 16384])
            except OSError:
                self._check(self._expect("F"))  # it may have said why it stopped
                raise
            if progress:
                progress(min(at + 16384, len(data)), len(data))
        self._check(self._expect("F"))

    @staticmethod
    def _check(answer: list[str]) -> None:
        if answer != ["0"]:
            code = int(answer[0]) if answer and answer[0].isdecimal() else -1
            raise BoardError(f"The camera board refused the update: {RESULTS.get(code, 'it gave no known reason')}.")


def status(connection: Connection) -> dict[str, Any]:
    """The version, and what the board says about its updates."""
    try:
        version, commit, protocol = connection.ask("V")
        slot, trial, number, _ = (int(f) for f in connection.ask("B"))
        return {"version": version, "commit": commit, "protocol": int(protocol), "slot": slot,
                "on_trial": bool(trial), "update_number": number}
    except ValueError as error:
        raise BoardError("The camera board's answer is damaged.") from error


def update(paired: Paired, package: Package, progress: Callable[[int, int], None] | None = None,
           restart_s: float = RESTART_S) -> dict[str, Any]:
    """Installs a package and makes sure that it stays. Connecting to the new
    version is what ends its trial, so this waits for it."""
    with Connection(paired) as connection:
        before = status(connection)
        connection.send_update(package, progress)
    deadline = time.monotonic() + restart_s
    last: Exception | None = None
    while time.monotonic() < deadline:
        time.sleep(1.0)
        try:
            with Connection(paired) as connection:
                after = status(connection)
        except (OSError, BoardError) as error:
            last = error
            continue
        if after["slot"] == before["slot"]:
            # The old version may still answer for a moment before it restarts.
            last = BoardError("the board still runs the version before")
            continue
        if not after["on_trial"] and after["update_number"] == package.number:
            return {"before": before, "after": after}
    raise BoardError(f"The update was sent, but the new version wasn't there after {restart_s:.0f} s ({last}). "
                     "The board returns to the version before by itself, about 3 minutes after its restart.")
