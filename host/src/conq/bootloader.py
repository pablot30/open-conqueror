"""Talks to the UNO's bootloader, Optiboot, over an open serial port.

It speaks the part of the STK500 version 1 protocol that Optiboot answers. This
module only reads: it can't write the chip's flash.
"""

from __future__ import annotations

import time
from typing import Any

BAUD = 115200
# After the reset the bootloader blinks for about 0.4 s before it listens, for about
# 1 s. Calls sent during the blinking can arrive cut in half, which makes it give up.
QUIET_S = 0.7
IN_SYNC, OK, END = 0x14, 0x10, 0x20
GET_SYNC, READ_SIGNATURE, LOAD_ADDRESS, READ_PAGE, LEAVE = 0x30, 0x75, 0x55, 0x74, 0x51
ATMEGA328P = bytes([0x1E, 0x95, 0x0F])
START = 0x7E00
# The bootloader's first instructions; firmware/uno/hal/bootloader checks the same.
FIRST_BYTES = bytes.fromhex("112484b714be81fff0d0")


class BootloaderError(Exception):
    pass


class Bootloader:
    def __init__(self, port: Any) -> None:
        self._port = port

    def sync(self, quiet: float = QUIET_S, timeout: float = 1.0) -> bool:
        """Waits for the bootloader to listen, then calls until it answers."""
        time.sleep(quiet)
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            self._port.write(bytes([GET_SYNC, END]))
            if self._read(2, 0.07) == bytes([IN_SYNC, OK]):
                time.sleep(0.05)  # answers to earlier calls may still be coming
                self._port.reset_input_buffer()
                return True
        return False

    def signature(self) -> bytes:
        return self._command(bytes([READ_SIGNATURE]), 3)

    def read(self, address: int, length: int) -> bytes:
        """Reads flash: up to 128 bytes from an even byte address."""
        if address % 2 or not 0 < length <= 128:
            raise ValueError("read 1 to 128 bytes from an even address")
        self._command(bytes([LOAD_ADDRESS]) + (address // 2).to_bytes(2, "little"), 0)
        return self._command(bytes([READ_PAGE]) + length.to_bytes(2, "big") + b"F", length)

    def leave(self) -> None:
        """Starts the firmware."""
        self._command(bytes([LEAVE]), 0)

    def _command(self, command: bytes, length: int) -> bytes:
        self._port.write(command + bytes([END]))
        answer = self._read(length + 2, 0.5)
        if len(answer) != length + 2 or answer[0] != IN_SYNC or answer[-1] != OK:
            raise BootloaderError(f"unexpected answer to command 0x{command[0]:02x}: {answer.hex() or 'nothing'}")
        return answer[1:-1]

    def _read(self, length: int, timeout: float) -> bytes:
        end = time.monotonic() + timeout
        data = b""
        while len(data) < length and time.monotonic() < end:
            data += self._port.read(length - len(data))
        return data
