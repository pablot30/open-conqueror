"""Our own camera board firmware over the board's USB port (firmware/camera/).

Messages are short text in braces, as with the robot. A photo is a header,
{P,length,crc32}, and then the JPEG's bytes.
"""

from __future__ import annotations

import time
import zlib
from dataclasses import asdict, dataclass
from typing import Any

from .link import PortError, usb_ports

# The ESP32-S3's built-in USB port.
USB_ID = (0x303A, 0x1001)
MAX_PHOTO_BYTES = 4 * 1024 * 1024
# ESP-IDF's esp_reset_reason_t.
RESET_REASONS = {0: "unknown", 1: "power on", 2: "reset pin", 3: "software", 4: "crash", 5: "interrupt watchdog",
                 6: "task watchdog", 7: "other watchdog", 8: "deep sleep", 9: "low voltage", 10: "SDIO", 11: "USB",
                 12: "JTAG", 13: "eFuse error", 14: "power glitch", 15: "CPU lockup"}
STARTING = -1  # the camera is still starting
START_TIMEOUT_S = 30.0  # without a sensor, the board takes about 20 s to give up
NETWORK_STATES = {0: "off", 1: "joining", 2: "joined"}
SENSORS = {0x26: "OV2640", 0x3660: "OV3660", 0x5640: "OV5640"}


class BoardError(PortError):
    """The camera board didn't answer as it should."""


def printable(text: str) -> str:
    """Text from the board, with control characters shown as escapes, so none reaches a terminal."""
    return "".join(c if c.isprintable() else c.encode("unicode_escape").decode("ascii") for c in text)


def choose_board_port(requested: str | None) -> str:
    if requested:
        return requested
    ports = [str(p["port"]) for p in usb_ports() if (p["vid"], p["pid"]) == USB_ID]
    if len(ports) == 1:
        return ports[0]
    if ports:
        raise PortError("Several ESP32-S3 boards found; pick one with --port: " + ", ".join(ports))
    raise PortError("The camera board isn't connected over USB. It needs a USB-A to USB-C cable.")


@dataclass
class Info:
    uptime_ms: int
    reset_reason: int
    flash_bytes: int
    psram_bytes: int
    sensor_id: int
    camera_error: int
    free_heap: int

    def to_dict(self) -> dict[str, Any]:
        return {**asdict(self), "reset": RESET_REASONS.get(self.reset_reason, "unknown"),
                "sensor": SENSORS.get(self.sensor_id)}

    def describe(self) -> str:
        if self.camera_error == STARTING:
            sensor = "camera still starting"
        elif self.camera_error:
            sensor = f"camera NOT started (error 0x{self.camera_error & 0xFFFFFFFF:x})"
        else:
            sensor = f"sensor {SENSORS.get(self.sensor_id, hex(self.sensor_id))}"
        return (f"{self.psram_bytes // 2**20} MB of PSRAM, {self.flash_bytes // 2**20} MB of flash, {sensor}, "
                f"up {self.uptime_ms / 1000:.0f} s since: {RESET_REASONS.get(self.reset_reason, 'unknown')}")


class CameraBoard:
    """`port` is an open serial port, such as pyserial's."""

    def __init__(self, port: Any) -> None:
        self._port = port

    def _read(self, count: int, deadline: float) -> bytes:
        data = b""
        while len(data) < count and time.monotonic() < deadline:
            data += self._port.read(count - len(data))
        return data

    def ask(self, letter: str, timeout: float = 3.0, fields: tuple[str, ...] = ()) -> list[str]:
        """Sends one request and returns its answer's fields, with control characters escaped. Skips other bytes."""
        self._port.reset_input_buffer()
        self._port.write(("{" + ",".join((letter, *fields)) + "}").encode())
        deadline = time.monotonic() + timeout
        body: bytes | None = None
        while time.monotonic() < deadline:
            byte = self._port.read(1)
            if byte == b"{":
                body = b""
            elif byte == b"}" and body is not None:
                answer = printable(body.decode("ascii", "replace")).split(",")
                if answer[0] == letter:
                    return answer[1:]
                if answer == ["E", "2"]:
                    raise BoardError("The camera board refused the setting, or couldn't store it.")
                if answer[0] == "E":
                    raise BoardError(f"The camera board doesn't know the request {letter}.")
                body = None
            elif body is not None and byte:
                body = body + byte if len(body) < 200 else None
        raise BoardError("The camera board doesn't answer. Is our firmware on it? Press RESET and try again.")

    def version(self) -> dict[str, Any]:
        # The board may restart when its port opens, so ask more than once.
        for attempt in range(5):
            try:
                version, commit, protocol = self.ask("V", 2.0)
                return {"version": version, "commit": commit, "protocol": int(protocol)}
            except BoardError:
                if attempt == 4:
                    raise
            except ValueError as error:
                raise BoardError("The camera board's version message is damaged.") from error
        raise AssertionError("unreachable")

    def info(self) -> Info:
        try:
            return Info(*(int(f) for f in self.ask("I")))
        except (TypeError, ValueError) as error:
            raise BoardError("The camera board's info message is damaged.") from error

    def started_info(self) -> Info:
        """The info once the camera has started, or has failed to."""
        deadline = time.monotonic() + START_TIMEOUT_S
        info = self.info()
        while info.camera_error == STARTING and time.monotonic() < deadline:
            time.sleep(0.3)
            info = self.info()
        return info

    def set_keys(self, link_key: bytes, update_key: bytes) -> None:
        """Pairs the board: the key shared with this computer, and the one that checks updates."""
        self._set("K", link_key.hex(), update_key.hex())

    def set_wifi(self, name: str, password: str) -> None:
        """The network to join. An empty name turns Wi-Fi off."""
        encoded = name.encode()
        if len(encoded) > 32:
            raise ValueError("a Wi-Fi network's name has at most 32 bytes")
        if encoded and not 8 <= len(password.encode()) <= 63:
            raise ValueError("a Wi-Fi password has 8 to 63 characters; networks without one aren't supported")
        self._set("W", encoded.hex(), password.encode().hex())

    def _set(self, letter: str, *fields: str) -> None:
        if self.ask(letter, 10.0, fields) != ["0"]:
            raise BoardError("The camera board didn't take the setting.")

    def network(self) -> dict[str, Any]:
        try:
            state, address, signal, reason = self.ask("N")
            return {"state": NETWORK_STATES[int(state)], "address": address, "signal_dbm": int(signal),
                    "reason": int(reason)}
        except (KeyError, ValueError) as error:
            raise BoardError("The camera board's network message is damaged.") from error

    def photo(self) -> bytes:
        """One JPEG, checked against its checksum."""
        fields = self.ask("P", 5.0)
        try:
            length, crc = int(fields[0]), int(fields[1], 16)
        except (IndexError, ValueError) as error:
            raise BoardError("The photo's header is damaged.") from error
        if length == 0:
            raise BoardError("The camera board couldn't take a photo.")
        if length > MAX_PHOTO_BYTES:
            raise BoardError(f"The photo's length, {length} bytes, can't be right.")
        deadline = time.monotonic() + 10.0
        if self._read(1, deadline) != b"\n":
            raise BoardError("The photo's header is damaged.")
        data = self._read(length, deadline)
        if len(data) != length:
            raise BoardError(f"Only {len(data)} of the photo's {length} bytes arrived.")
        if zlib.crc32(data) != crc:
            raise BoardError("The photo arrived damaged.")
        if not data.startswith(b"\xff\xd8"):
            raise BoardError("The photo isn't a JPEG.")
        return data
