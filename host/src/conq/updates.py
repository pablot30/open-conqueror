"""Signed updates for our camera board firmware (firmware/camera/services/updater/).

A package is a 128-byte header, its signature and the firmware. The private key
that signs stays on this computer, in the keys folder, protected by a passphrase.
Signing needs the `cryptography` package: pip install "host[signing]".
"""

from __future__ import annotations

import hashlib
import json
import os
import secrets
import struct
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Any

MAGIC = b"OCPK"
FORMAT, CAMERA_BOARD, ROBOT = 1, 1, 1
HEADER = struct.Struct("<4sBBHII32s24s56x")
SIGNATURE_BYTES = 64
START_BYTES = HEADER.size + SIGNATURE_BYTES
SLOT_BYTES = 0x330000  # firmware/camera/partitions.csv
PROJECT = "open-conqueror-camera"


class UpdateError(ValueError):
    """An update, or a key for it, can't be used."""


# --- The keys folder ---------------------------------------------------------

def keys_folder() -> Path:
    """Outside the repo, so nothing in it can be committed. CONQ_KEYS moves it."""
    return Path(os.environ.get("CONQ_KEYS") or Path.home() / ".open-conqueror")


def write_private(path: Path, data: bytes) -> None:
    """A file that only this user can read (on Windows, the user's folder protects it)."""
    path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    temporary = path.with_name(path.name + ".new")
    temporary.unlink(missing_ok=True)
    with os.fdopen(os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "wb") as file:
        file.write(data)
    temporary.replace(path)


@dataclass
class Paired:
    """What this computer remembers about its camera board."""
    link_key: bytes
    address: str = ""

    @staticmethod
    def path() -> Path:
        return keys_folder() / "camera-board.json"

    @classmethod
    def load(cls) -> Paired | None:
        try:
            data = json.loads(cls.path().read_text(encoding="utf-8"))
            key = bytes.fromhex(data["link_key"])
            if len(key) != 32:
                raise ValueError
            return cls(key, str(data.get("address", "")))
        except FileNotFoundError:
            return None
        except (ValueError, KeyError, TypeError) as error:
            raise UpdateError(f"{cls.path()} is damaged. Pair again with: conq board pair") from error

    @classmethod
    def new(cls) -> Paired:
        return cls(secrets.token_bytes(32))

    def save(self) -> None:
        text = json.dumps({"link_key": self.link_key.hex(), "address": self.address}, indent=2) + "\n"
        write_private(self.path(), text.encode())


# --- The signing key ---------------------------------------------------------

def crypto() -> Any:
    try:
        from cryptography.hazmat.primitives import hashes, serialization
        from cryptography.hazmat.primitives.asymmetric import ec, utils
    except ImportError as error:
        raise UpdateError('Signing needs one more package. In the virtual environment: pip install -e "host[signing]"') \
            from error

    class Names:
        pass

    names = Names()
    names.hashes, names.serialization, names.ec, names.utils = hashes, serialization, ec, utils  # type: ignore[attr-defined]
    return names


def private_key_path() -> Path:
    return keys_folder() / "update-key.pem"


def public_key_path() -> Path:
    return keys_folder() / "update-key.pub"


def create_key(passphrase: str) -> bytes:
    """Makes the key pair and returns the public key. Never replaces one that's there."""
    c = crypto()
    if private_key_path().exists():
        raise UpdateError(f"There is already a key in {private_key_path()}. A board that trusts it would refuse "
                          "updates signed with a new one until it's paired again. To start over, move it away first.")
    key = c.ec.generate_private_key(c.ec.SECP256R1())
    protection = (c.serialization.BestAvailableEncryption(passphrase.encode()) if passphrase
                  else c.serialization.NoEncryption())
    write_private(private_key_path(), key.private_bytes(
        c.serialization.Encoding.PEM, c.serialization.PrivateFormat.PKCS8, protection))
    public = key.public_key().public_bytes(c.serialization.Encoding.X962,
                                           c.serialization.PublicFormat.UncompressedPoint)
    write_private(public_key_path(), public.hex().encode() + b"\n")
    return public


def public_key() -> bytes:
    try:
        key = bytes.fromhex(public_key_path().read_text(encoding="ascii").strip())
    except FileNotFoundError as error:
        raise UpdateError("There is no key to sign updates with yet. Make one with: conq board key") from error
    except ValueError as error:
        raise UpdateError(f"{public_key_path()} is damaged.") from error
    if len(key) != 65 or key[0] != 4:
        raise UpdateError(f"{public_key_path()} is damaged.")
    return key


def key_needs_passphrase() -> bool:
    try:
        return b"ENCRYPTED" in private_key_path().read_bytes()
    except FileNotFoundError as error:
        raise UpdateError("There is no key to sign updates with yet. Make one with: conq board key") from error


# --- Packages ----------------------------------------------------------------

def firmware_version(image: bytes) -> str:
    """The version inside an ESP-IDF app image, after checking that it's ours."""
    # The image and segment headers take 32 bytes; esp_app_desc_t comes next.
    if len(image) < 288 or image[0] != 0xE9 or image[32:36] != bytes.fromhex("3254cdab"):
        raise UpdateError("This isn't an ESP32 app image. The one to sign is open-conqueror-camera.bin, "
                          "not camera-flash-at-0.bin.")
    version, project = (image[at:at + 32].split(b"\0")[0].decode("ascii", "replace") for at in (48, 80))
    if project != PROJECT:
        raise UpdateError(f"This image is {project!r}, not the camera board's firmware.")
    if not (version.isascii() and version.isprintable()):
        raise UpdateError("The version in this image isn't plain text.")
    if len(image) > SLOT_BYTES:
        raise UpdateError(f"The image has {len(image)} bytes, and the board has room for {SLOT_BYTES}.")
    return version


def header(image: bytes, number: int, version: str) -> bytes:
    return HEADER.pack(MAGIC, FORMAT, CAMERA_BOARD, ROBOT, number, len(image),
                       hashlib.sha256(image).digest(), version.encode("ascii")[:24])


def sign(image: bytes, passphrase: str, number: int | None = None) -> bytes:
    """The package. Its number is the time in seconds, so a later one is always higher."""
    c = crypto()
    start = header(image, int(time.time()) if number is None else number, firmware_version(image))
    try:
        key = c.serialization.load_pem_private_key(private_key_path().read_bytes(),
                                                   passphrase.encode() if passphrase else None)
    except FileNotFoundError as error:
        raise UpdateError("There is no key to sign updates with yet. Make one with: conq board key") from error
    except (ValueError, TypeError) as error:
        raise UpdateError("The key didn't open. Is the passphrase right?") from error
    r, s = c.utils.decode_dss_signature(key.sign(start, c.ec.ECDSA(c.hashes.SHA256())))
    return start + r.to_bytes(32, "big") + s.to_bytes(32, "big") + image


@dataclass
class Package:
    data: bytes
    number: int
    version: str

    @property
    def start(self) -> bytes:
        return self.data[:START_BYTES]

    @property
    def firmware(self) -> bytes:
        return self.data[START_BYTES:]


def read_package(data: bytes) -> Package:
    """Checks what can be checked without the key. The board checks the signature."""
    if len(data) < START_BYTES or data[:4] != MAGIC:
        raise UpdateError("This isn't a signed update. Make one with: conq board sign")
    _, form, part, robot, number, length, digest, version = HEADER.unpack(data[:HEADER.size])
    if (form, part, robot) != (FORMAT, CAMERA_BOARD, ROBOT):
        raise UpdateError("This update is for something else, or needs a newer conq.")
    image = data[START_BYTES:]
    if len(image) != length or hashlib.sha256(image).digest() != digest:
        raise UpdateError("This update file is damaged.")
    text = version.rstrip(b"\0").decode("ascii", "replace")
    return Package(data, number, "".join(c if c.isprintable() else "?" for c in text))
