"""Rehearses the camera board's signed updates in Espressif's emulator (D3, S11, S12).

The board's firmware runs whole, with its bootloader, flash and cryptography.
Two things differ from the real board: a simulated network port replaces Wi-Fi,
and there's no camera. The computer's side is the real `conq` code.

It needs ESP-IDF 5.5.7's environment, qemu-system-xtensa from Espressif on PATH,
and conq with its signing extra. It takes about 5 minutes after the build:

    python tests/emulator/camera_update.py
"""

from __future__ import annotations

import hashlib
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
from collections.abc import Callable
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "host" / "src"), str(ROOT / "scripts")]

import dev  # noqa: E402
from conq import boardlink, updates  # noqa: E402
from conq.board import BoardError  # noqa: E402

FIRMWARE = ROOT / "firmware" / "camera"
BUILD = ROOT / "build" / "camera-emulator"
NVS_AT, NVS_SIZE, FLASH_SIZE = 0x9000, 0x5000, 8 * 2**20
SLOT_START = ("offset 0x10000", "offset 0x340000")


def build() -> bytes:
    """Builds the emulator's version and returns its app image."""
    dev.write_build_info("camera", dev.git_commit())
    defaults = f"{FIRMWARE / 'sdkconfig.defaults'};{FIRMWARE / 'sdkconfig.emulator'}"
    idf = Path(os.environ["IDF_PATH"]) / "tools" / "idf.py"
    subprocess.run([sys.executable, str(idf), "-C", str(FIRMWARE), "-B", str(BUILD),
                    f"-DSDKCONFIG={BUILD / 'sdkconfig'}", f"-DSDKCONFIG_DEFAULTS={defaults}", "build"],
                   check=True, stdout=subprocess.DEVNULL)
    return (BUILD / "open-conqueror-camera.bin").read_bytes()


def flash_image(paired: updates.Paired, public: bytes, folder: Path) -> Path:
    """The whole flash, with the keys already stored as pairing over USB would."""
    table = folder / "nvs.csv"
    table.write_text("key,type,encoding,value\nconqueror,namespace,,\n"
                     f"keys,data,hex2bin,{(paired.link_key + public).hex()}\n", encoding="ascii")
    generator = Path(os.environ["IDF_PATH"]) / "components/nvs_flash/nvs_partition_generator/nvs_partition_gen.py"
    subprocess.run([sys.executable, str(generator), "generate", str(table), str(folder / "nvs.bin"), hex(NVS_SIZE)],
                   check=True, stdout=subprocess.DEVNULL)
    image = bytearray(dev.merge_images(BUILD, "flash.bin").read_bytes())
    image += b"\xff" * (FLASH_SIZE - len(image))
    image[NVS_AT:NVS_AT + NVS_SIZE] = (folder / "nvs.bin").read_bytes()
    path = folder / "flash.bin"
    path.write_bytes(image)
    return path


class Emulator:
    def __init__(self, flash: Path, extra: list[str] | None = None) -> None:
        with socket.socket() as probe:
            probe.bind(("127.0.0.1", 0))
            self.port = probe.getsockname()[1]
        self.log = flash.with_name("uart.txt")
        self.process = subprocess.Popen(
            ["qemu-system-xtensa", "-machine", "esp32s3", "-display", "none", "-monitor", "none",
             "-serial", f"file:{self.log}", *(extra or []), "-drive", f"file={flash},if=mtd,format=raw",
             "-nic", f"user,model=open_eth,hostfwd=tcp:127.0.0.1:{self.port}-:{boardlink.PORT}"])

    def starts(self) -> list[int]:
        """The slot of every start so far, from the bootloader's log."""
        lines = self.log.read_text(encoding="utf-8", errors="replace").splitlines() if self.log.exists() else []
        return [i for line in lines if "Loaded app from partition" in line
                for i, text in enumerate(SLOT_START) if line.split("\x1b")[0].strip().endswith(text)
                or text + "\x1b" in line]

    def wait_for_starts(self, count: int, seconds: float) -> list[int]:
        end = time.monotonic() + seconds
        while len(self.starts()) < count and time.monotonic() < end:
            time.sleep(0.5)
        return self.starts()

    def stop(self) -> None:
        self.process.kill()
        self.process.wait()


failures = 0


def check(name: str, ok: bool, detail: object = "") -> None:
    global failures
    failures += not ok
    print(f"{'ok    ' if ok else 'FAILED'} {name} {detail}".rstrip(), flush=True)


def refused(name: str, action: Callable[[], object], reason: str) -> None:
    try:
        action()
    except (BoardError, OSError) as error:
        check(name, reason in str(error), error)
    else:
        check(name, False, "it was accepted")


def send(paired: updates.Paired, data: bytes) -> None:
    with boardlink.Connection(paired) as connection:
        connection.send_update(updates.Package(data, 0, ""))


def rehearse(app: bytes, folder: Path) -> None:
    public = updates.create_key("")
    paired = updates.Paired.new()
    emulator = Emulator(flash_image(paired, public, folder))
    paired.address = f"127.0.0.1:{emulator.port}"
    try:
        end = time.monotonic() + 60
        while True:
            try:
                with boardlink.Connection(paired) as connection:
                    first = boardlink.status(connection)
                break
            except (BoardError, OSError):
                if time.monotonic() > end:
                    raise
                time.sleep(1)
        check("starts and proves that it holds the key", first["slot"] == 0 and not first["on_trial"], first)

        with boardlink.Connection(paired) as connection:
            network = connection.ask("N")
        check("reports its address", network[:2] == ["2", "10.0.2.15"], network)
        stranger = updates.Paired(bytes(32), paired.address)
        refused("refuses a computer with another key", lambda: boardlink.Connection(stranger), "isn't paired")

        good = updates.sign(app, "", number=1000)
        middle = len(good) // 2
        refused("refuses a changed header", lambda: send(paired, good[:8] + b"\xff" + good[9:]), "isn't signed")
        refused("refuses a changed firmware",
                lambda: send(paired, good[:middle] + bytes([good[middle] ^ 1]) + good[middle + 1:]), "damaged")
        updates.private_key_path().rename(folder / "right-key.pem")
        updates.create_key("")
        other = updates.sign(app, "", number=1001)
        updates.private_key_path().unlink()
        (folder / "right-key.pem").rename(updates.private_key_path())
        refused("refuses an update signed with another key", lambda: send(paired, other), "isn't signed")
        connection = boardlink.Connection(paired)
        connection._send("{F}")
        connection._socket.sendall(good[:updates.START_BYTES])
        connection._expect("F")
        connection._socket.sendall(app[:300000])
        connection.close()
        with boardlink.Connection(paired) as connection:
            now = boardlink.status(connection)
        check("a broken connection changes nothing", now == first, now)

        result = boardlink.update(paired, updates.read_package(good))
        check("installs a signed update, which stays", result["after"]["slot"] == 1, result["after"])
        refused("refuses an older update", lambda: send(paired, updates.sign(app, "", number=999)), "newer update")
        check("no other restarts so far", emulator.starts() == [0, 1], emulator.starts())

        send(paired, updates.sign(app, "", number=2000))
        print("       Installed a version that no computer reaches. It should give up after 3 minutes.", flush=True)
        starts = emulator.wait_for_starts(4, 260)
        check("a version nobody reaches is undone", starts == [0, 1, 0, 1], starts)
        time.sleep(5)
        with boardlink.Connection(paired) as connection:
            now = boardlink.status(connection)
        check("and the version before runs, with its number",
              now["slot"] == 1 and now["update_number"] == 1000 and not now["on_trial"], now)

        send(paired, updates.sign(crashing(app), "", number=3000))
        starts = emulator.wait_for_starts(6, 60)
        check("a version that crashes is undone", starts[:6] == [0, 1, 0, 1, 0, 1], starts)
    finally:
        emulator.stop()


def crashing(app: bytes) -> bytes:
    """The same image, but app_main() starts with an illegal instruction. Its own
    checksum and hash are made right again, so only running it shows the fault."""
    symbols = subprocess.run(["xtensa-esp32s3-elf-nm", str(BUILD / "open-conqueror-camera.elf")],
                             check=True, capture_output=True, text=True).stdout.splitlines()
    address = next(int(line.split()[0], 16) for line in symbols if line.endswith(" app_main"))
    image = bytearray(app[:-32])
    at = 24  # after the image header: segments of address, length and data
    for _ in range(image[1]):
        start, length = struct.unpack_from("<II", image, at)
        at += 8
        if start <= address < start + length:
            code = at + address - start
            for i in range(code, code + 3):
                image[-1] ^= image[i]  # the checksum is the XOR of all data
                image[i] = 0
            return bytes(image) + hashlib.sha256(image).digest()
        at += length
    raise ValueError("app_main isn't in the image")


def main() -> int:
    if not os.environ.get("IDF_PATH") or not shutil.which("qemu-system-xtensa"):
        sys.exit("This needs ESP-IDF's environment and Espressif's qemu-system-xtensa on PATH.")
    app = build()
    with tempfile.TemporaryDirectory() as name:
        folder = Path(name)
        os.environ["CONQ_KEYS"] = str(folder / "keys")
        rehearse(app, folder)
    print(f"{failures} failed" if failures else "Everything passed.")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
