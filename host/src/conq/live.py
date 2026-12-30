"""The live view: the replay page, fed with a recording while it grows (D7, D9).

    robot -> Robot (link.py) -> recording on disk -> Feed -> Server -> browser

The recording is the only source, so watching the robot and watching a
`conq test` that another conq is running work the same way, and what the page
showed can always be replayed.

The server listens on 127.0.0.1 only, on a free port, and answers two
addresses: the page, and its updates as server-sent events. It takes no input
from the page. It checks the Host header, so another website can't reach it
through a name that points to this computer.
"""

from __future__ import annotations

import json
import socketserver
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from types import TracebackType
from typing import Any, BinaryIO, Callable

from . import replay

POLL_S = 0.05  # how often the recording is read
UPDATE_S = 0.1  # how often the page hears: the robot's fastest messages come every 100 ms
LOOK_S = 1.0  # how often to look for a newer recording
READ_BYTES = 1_000_000
MARGIN_BYTES = 1_000_000  # room for what still arrives while a full recording ends
MAX_LINE = 10_000  # bytes; the longest usable line is far shorter
MAX_VIEWERS = 8


def newest_log(path: Path) -> Path | None:
    """The file given, or a folder's recording that was written to last: its
    own, or one of its runs'. None while there is none."""
    if path.is_file():
        return path
    newest: tuple[float, str, Path] | None = None
    for pattern in ("*.jsonl", "logs/*.jsonl", "*/logs/*.jsonl"):
        for log in path.glob(pattern):
            try:
                candidate = (log.stat().st_mtime, log.as_posix(), log)
            except OSError:  # it went away meanwhile
                continue
            if newest is None or candidate[:2] > newest[:2]:
                newest = candidate
    return newest[2] if newest else None


class Cursor:
    """How much of the recording one viewer has."""

    def __init__(self) -> None:
        self.start(-1)  # no recording yet

    def start(self, generation: int) -> None:
        self.generation = generation
        self.series: dict[str, int] = {}
        self.lanes: dict[str, int] = {}
        self.events = 0


class Feed:
    """Reads a growing recording and tells each viewer what it has gained."""

    def __init__(self, find: Callable[[], Path | None]) -> None:
        self._find = find  # asked again and again: a newer recording takes over
        self._lock = threading.Lock()
        self._stop = threading.Event()
        self._file: BinaryIO | None = None
        self._path: Path | None = None
        self._looked = 0.0
        self.ended = False
        self.messages = 0
        self._generation = 0
        self._reset()
        self._thread = threading.Thread(target=self._run, daemon=True)

    def _reset(self) -> None:
        self._decoder = replay.Decoder()
        self._rest = b""  # a line that isn't complete yet
        self._dropping = False  # inside a line that's too long
        self._bytes = 0
        self._last = 0.0  # the newest message's time in the recording
        self._arrived: float | None = None  # and when it was read, on this computer's clock
        self._skipped = 0
        self.messages = 0

    def start(self) -> None:
        self._thread.start()

    @property
    def full(self) -> bool:
        """Whether the recording is nearly as long as `conq replay` can open."""
        return self._bytes >= replay.MAX_FILE_BYTES - MARGIN_BYTES

    def close(self) -> None:
        self._stop.set()
        if self._thread.is_alive():
            self._thread.join(timeout=2)
        with self._lock:
            self._read()  # what was written since the last look
            if self._file is not None:
                self._file.close()
                self._file = None
            self.ended = True

    def _run(self) -> None:
        while not self._stop.wait(POLL_S):
            self.poll()

    def poll(self) -> None:
        with self._lock:
            now = time.monotonic()
            if self._path is None or now - self._looked >= LOOK_S:
                self._looked = now
                self._open(self._find())
            self._read()

    def _open(self, path: Path | None) -> None:
        if path is None or path == self._path:
            return
        try:
            file = path.open("rb")
        except OSError:
            return  # try again at the next look
        if self._file is not None:
            self._file.close()
        self._file, self._path = file, path
        self._generation += 1
        self._reset()

    def _read(self) -> None:
        while self._file is not None and self._bytes < replay.MAX_FILE_BYTES:
            try:
                data = self._file.read(READ_BYTES)
            except OSError:
                return
            if not data:
                return
            self._bytes += len(data)
            *lines, self._rest = (self._rest + data).split(b"\n")
            for line in lines:
                if self._dropping:  # its start was too long, and was counted
                    self._dropping = False
                    continue
                self._line(line)
            if len(self._rest) > MAX_LINE:
                self._skipped += not self._dropping
                self._dropping = True
            if self._dropping:
                self._rest = b""
            if self._bytes >= replay.MAX_FILE_BYTES:
                self._decoder.event(self._last, "fault", "The live view stops here: the recording is over "
                                                         f"{replay.MAX_FILE_BYTES // 1_000_000} MB")

    def _line(self, line: bytes) -> None:
        if not line.strip():
            return
        message = replay.parse_line(line.decode("utf-8", errors="replace")) if len(line) <= MAX_LINE else None
        if message is None:
            self._skipped += 1
            return
        t, direction, text = message
        self._last = max(self._last, t)  # two threads write, so times can swap by a moment
        self._arrived = time.monotonic()
        self.messages += 1
        self._decoder.feed(self._last, direction, text)

    def update(self, cursor: Cursor) -> dict[str, Any]:
        """What this viewer doesn't have yet, and moves its cursor on."""
        with self._lock:
            decoder = self._decoder
            reset = cursor.generation != self._generation
            if reset:
                cursor.start(self._generation)
            quiet = None if self._arrived is None else 0.0 if self.ended else time.monotonic() - self._arrived
            signals = {}
            for key, (times, values) in decoder.series.items():
                start = cursor.series.get(key, 0)
                if len(times) > start:
                    signals[key] = [times[start:], values[start:]]
                    cursor.series[key] = len(times)
            lanes = {}
            for title, lane in decoder.lanes.items():
                start = max(0, cursor.lanes.get(title, 0) - 1)  # again from the last span, which may have grown
                lanes[title] = [start, lane.data(start)]
                cursor.lanes[title] = len(lane.spans)
            first = max(cursor.events, len(decoder.events) - replay.MAX_EVENTS)
            events, left_out = decoder.events[first:], first - cursor.events
            cursor.events = len(decoder.events)
            return {
                "reset": reset, "ended": self.ended, "quiet": quiet,
                "run": f"{replay.run_folder(self._path).name}, {self._path.stem}" if self._path else "",
                "about": {"duration": round(self._last + (quiet or 0.0), 2), "messages": self.messages,
                          "skipped": self._skipped, "unknown": dict(decoder.unknown.most_common(20)),
                          "firmware": decoder.version, "newer_protocol": replay.newer_protocol(decoder.version)},
                "signals": signals, "lanes": lanes, "events": events, "events_left_out": left_out,
            }


def empty_run() -> dict[str, Any]:
    """The page's data before the first update: every chart and lane, with nothing in them."""
    return {"run": "", "live": True, "max_events": replay.MAX_EVENTS, "recordings": [{
        "name": "live", "duration": 0, "messages": 0, "skipped": 0, "unknown": {}, "firmware": {},
        "newer_protocol": False, "started": "", "status": "", "checks": [], "events": [], "events_left_out": 0,
        "charts": [{**chart, "signals": [{"key": key, "name": name, "t": [], "v": []}
                                         for key, name in chart["signals"]]} for chart in replay.CHARTS],
        "lanes": [{"title": title, "spans": [], "hold": replay.COMMAND_HOLD_S if title == "Command" else replay.GAP_S}
                  for title in replay.LANES]}]}


class _Http(ThreadingHTTPServer):
    daemon_threads = True

    def server_bind(self) -> None:
        # HTTPServer would look up this computer's name, which can take seconds.
        socketserver.TCPServer.server_bind(self)
        self.server_name, self.server_port = self.server_address[:2]

    def handle_error(self, request: Any, client_address: Any) -> None:
        pass  # the browser closed a connection


class Server:
    """Serves the live view while it's open: `with Server(feed) as server`."""

    def __init__(self, feed: Feed) -> None:
        self.feed = feed
        self._stopped = threading.Event()
        self._viewers = threading.BoundedSemaphore(MAX_VIEWERS)
        page = replay.page(empty_run(), connect="'self'").encode("utf-8")
        outer = self

        class Handler(BaseHTTPRequestHandler):
            timeout = 10  # a connection that sends or takes nothing

            def do_GET(self) -> None:
                if self.headers.get("Host") not in outer.hosts:
                    self.send_error(403)
                elif self.path == "/":
                    self.start("text/html; charset=utf-8")
                    self.wfile.write(page)
                elif self.path == "/updates":
                    if not outer._viewers.acquire(blocking=False):
                        self.send_error(503, "Too many viewers")
                        return
                    try:
                        self.start("text/event-stream")
                        outer._send_updates(self.wfile)
                    finally:
                        outer._viewers.release()
                else:
                    self.send_error(404)

            def start(self, content_type: str) -> None:
                self.send_response(200)
                for name, value in (("Content-Type", content_type), ("Cache-Control", "no-store"),
                                    ("X-Content-Type-Options", "nosniff"), ("X-Frame-Options", "DENY")):
                    self.send_header(name, value)
                self.end_headers()

            def log_message(self, format: str, *args: Any) -> None:
                pass

        self._http = _Http(("127.0.0.1", 0), Handler)
        port = self._http.server_port
        self.hosts = (f"127.0.0.1:{port}", f"localhost:{port}")
        self.url = f"http://127.0.0.1:{port}/"
        self._thread = threading.Thread(target=self._http.serve_forever, kwargs={"poll_interval": 0.1}, daemon=True)

    def _send_updates(self, out: Any) -> None:
        cursor = Cursor()
        while True:
            stopped = self._stopped.wait(UPDATE_S)
            update = self.feed.update(cursor)
            out.write(b"data: " + json.dumps(update, allow_nan=False, separators=(",", ":")).encode("ascii") + b"\n\n")
            out.flush()
            if stopped:
                return

    def __enter__(self) -> "Server":
        self.feed.start()
        self._thread.start()
        return self

    def __exit__(self, kind: type[BaseException] | None, error: BaseException | None,
                 trace: TracebackType | None) -> None:
        self.feed.close()
        self._stopped.set()  # each viewer gets the last update, which says it ended
        time.sleep(2 * UPDATE_S)
        self._http.shutdown()
        self._http.server_close()
