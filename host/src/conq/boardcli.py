"""`conq board`: pair the camera board over USB, and send it signed updates over Wi-Fi."""

from __future__ import annotations

import argparse
import getpass
import os
import sys
import time
from collections.abc import Callable
from pathlib import Path
from typing import Any

import serial

from . import board, boardlink, updates
from .link import PortError

Output = Callable[[argparse.Namespace, dict[str, Any], str], int]
JOIN_S = 30.0


def secret(variable: str, prompt: str) -> str:
    """From the environment if it's there, so that no prompt is needed. Never from an
    argument, which other programs and the shell's history could see."""
    value = os.environ.get(variable)
    return value if value is not None else getpass.getpass(prompt)


def read_file(name: str) -> bytes:
    try:
        return Path(name).read_bytes()
    except OSError as error:
        raise ValueError(f"can't read {name}: {error.strerror}") from error


def make_key(args: argparse.Namespace, output: Output) -> int:
    passphrase = "" if args.no_passphrase else secret("CONQ_KEY_PASSPHRASE", "New passphrase for the update key: ")
    if not args.no_passphrase:
        if len(passphrase) < 8:
            raise ValueError("the passphrase needs at least 8 characters")
        if "CONQ_KEY_PASSPHRASE" not in os.environ and getpass.getpass("The same again: ") != passphrase:
            raise ValueError("the two passphrases differ")
    public = updates.create_key(passphrase)
    return output(args, {"ok": True, "folder": str(updates.keys_folder()), "public_key": public.hex()},
                  f"The key is in {updates.private_key_path()}. Keep a copy somewhere safe, and share it with nobody: "
                  "whoever has it can install anything on your robot.\nNow pair the camera board: conq board pair")


def sign(args: argparse.Namespace, output: Output) -> int:
    image = Path(args.firmware)
    out = Path(args.out) if args.out else image.with_suffix(".update")
    data = read_file(args.firmware)
    version = updates.firmware_version(data)
    passphrase = (secret("CONQ_KEY_PASSPHRASE", "Passphrase of the update key: ")
                  if updates.key_needs_passphrase() else "")
    package = updates.read_package(updates.sign(data, passphrase))
    out.write_bytes(package.data)
    return output(args, {"ok": True, "file": str(out), "version": version, "update_number": package.number},
                  f"Signed version {version} as update {package.number}: {out}")


def pair(args: argparse.Namespace, output: Output) -> int:
    key = updates.public_key()
    password = "" if args.wifi_off else secret("CONQ_WIFI_PASSWORD", f"Password of {args.wifi}: ")
    # The same key again, if there is one, so pairing twice does no harm.
    paired = updates.Paired.load() or updates.Paired.new()
    port = board.choose_board_port(args.port)
    try:
        with serial.Serial(port, timeout=0.2) as usb:
            camera = board.CameraBoard(usb)
            firmware = camera.version()
            if firmware["protocol"] < 2:
                raise PortError("The camera board's firmware is too old for Wi-Fi. Flash the current one over USB.")
            camera.set_keys(paired.link_key, key)
            camera.set_wifi("" if args.wifi_off else args.wifi, password)
            network = camera.network()
            deadline = time.monotonic() + JOIN_S
            while not args.wifi_off and network["state"] != "joined" and time.monotonic() < deadline:
                time.sleep(0.5)
                network = camera.network()
    except serial.SerialException as error:
        raise PortError(f"The connection to {port} failed: {error}") from error
    if network["state"] == "joined":
        paired.address = network["address"]
    paired.save()
    data = {"ok": args.wifi_off or network["state"] == "joined", "port": port, "firmware": firmware,
            "network": network}
    if args.wifi_off:
        return output(args, data, "Paired. Wi-Fi is off.")
    if network["state"] != "joined":
        return output(args, data, f"Paired, but the board hasn't joined {args.wifi} (reason {network['reason']}). "
                                  "Check the name and password. It needs a 2.4 GHz network with WPA2 or WPA3.")
    return output(args, data, f"Paired. The board joined {args.wifi} as {network['address']}, "
                              f"signal {network['signal_dbm']} dBm.")


def paired_board(args: argparse.Namespace) -> updates.Paired:
    paired = updates.Paired.load()
    if paired is None:
        raise PortError("No camera board is paired with this computer yet. Over USB: conq board pair")
    paired.address = args.address or paired.address
    if not paired.address:
        raise PortError("The board's address isn't known. Pair again, or give --address.")
    return paired


def describe(status: dict[str, Any]) -> str:
    trial = ", on trial" if status["on_trial"] else ""
    return f"version {status['version']} ({status['commit']}), update {status['update_number'] or 'none, flashed over USB'}{trial}"


def show(args: argparse.Namespace, output: Output) -> int:
    paired = paired_board(args)
    try:
        with boardlink.Connection(paired) as connection:
            status = boardlink.status(connection)
    except OSError as error:
        raise PortError(f"The camera board doesn't answer at {paired.address}: {error}") from error
    return output(args, {"ok": True, "address": paired.address, **status}, f"Camera board: {describe(status)}")


def update(args: argparse.Namespace, output: Output) -> int:
    package = updates.read_package(read_file(args.update))
    paired = paired_board(args)
    shown = -1

    def progress(sent: int, total: int) -> None:
        nonlocal shown
        percent = 100 * sent // total
        if percent // 10 > shown // 10 and not args.json:
            print(f"Sent {percent}%", file=sys.stderr, flush=True)
            shown = percent

    try:
        result = boardlink.update(paired, package, progress)
    except OSError as error:
        raise PortError(f"The connection to the camera board at {paired.address} failed: {error}") from error
    return output(args, {"ok": True, "address": paired.address, **result},
                  f"Installed. Before: {describe(result['before'])}. Now: {describe(result['after'])}.")


def add_commands(sub: Any, output: Output) -> None:
    parser = sub.add_parser("board", help="the camera board's Wi-Fi and signed updates, with our firmware on it")
    actions = parser.add_subparsers(dest="action", required=True)

    def add(name: str, function: Callable[[argparse.Namespace, Output], int], text: str) -> argparse.ArgumentParser:
        p = actions.add_parser(name, help=text, description=text[0].upper() + text[1:] + ".")
        p.add_argument("--json", action="store_true", help="print one JSON object")
        p.set_defaults(func=lambda args: function(args, output))
        return p

    p = add("key", make_key, "make the key that signs updates, once")
    p.add_argument("--no-passphrase", action="store_true", help="store it unprotected, such as for a test")
    p = add("sign", sign, "sign a firmware image, so that the board accepts it")
    p.add_argument("firmware", help="open-conqueror-camera.bin, from CI or a build")
    p.add_argument("--out", metavar="FILE", help="where to write the update (default: next to it, .update)")
    p = add("pair", pair, "over USB, give the board its keys and the Wi-Fi password")
    group = p.add_mutually_exclusive_group(required=True)
    group.add_argument("--wifi", metavar="NAME", help="the network to join; it asks for the password")
    group.add_argument("--wifi-off", action="store_true", help="stay off Wi-Fi, and forget the network")
    p.add_argument("--port", help="the camera board's own USB port, if it isn't found by itself")
    for name, function, text in (("status", show, "over Wi-Fi, show the version and its state"),
                                 ("update", update, "over Wi-Fi, install a signed update and check that it stays")):
        p = add(name, function, text)
        p.add_argument("--address", metavar="HOST[:PORT]", help="the board's address, if it has changed")
        if name == "update":
            p.add_argument("update", help="the file from: conq board sign")
