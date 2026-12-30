"""The protocol check: a change to the messages needs a new protocol version (D4)."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))

import protocolcheck as check  # noqa: E402

SAFETY = "firmware/uno/services/safety/src/safety.h"
LINE = "firmware/uno/modes/linefollow/src/linefollow.h"


class InterfaceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.files = check.read_folder(ROOT)
        cls.before = check.interface(cls.files)

    def changed(self, path: str, old: str, new: str) -> list[str]:
        self.assertIn(old, self.files[path])
        after = check.interface({**self.files, path: self.files[path].replace(old, new, 1)})
        return [line.partition(":")[0] for line in check.changes(self.before, after)]

    def test_changes_a_computer_would_notice(self) -> None:
        cases = [
            (check.MAIN, "  message.field(lastOutput.left);\n", "", "message {T}"),
            (check.MAIN, "message.field(static_cast<int32_t>(battery.millivolts()));",
             "message.field(static_cast<int32_t>(battery.millivolts() / 10));", "message {T}"),
            (check.MAIN, "MessageWriter message('R')", "MessageWriter message('Y')", "message {R}"),
            (check.MAIN, "kTelemetryEveryFrames = 10U", "kTelemetryEveryFrames = 20U", "timing of sendTelemetry"),
            (check.MAIN, "Serial.begin(9600)", "Serial.begin(19200)", "baud rate"),
            (check.MAIN, "flags |= 0x02U", "flags |= 0x08U", "fault bits"),
            (check.MAIN, "sendIr(0U, 0U, 3)", "sendIr(0U, 0U, 4)", "numbers sent"),
            (SAFETY, "kStopped = 2", "kStopped = 3", "numbers of DriveState"),
            (LINE, "kSearchSecond = 7,", "kSearchSecond = 7,\n  kPark = 8,", "numbers of LinePhase"),
            (check.LINK, 'equals(body, "C")', 'equals(body, "B")', "command words"),
            (check.COMMANDS, "D,101,0 -> invalid", "D,101,0 -> drive 101 0", "command {D,101,0}"),
            (check.COMMANDS, "D,101,0 -> invalid\n", "", "command {D,101,0}"),
        ]
        for path, old, new, expected in cases:
            with self.subTest(change=new or f"no {old}"):
                self.assertIn(expected, self.changed(path, old, new))

    def test_changes_it_would_not(self) -> None:
        cases = [
            (check.MAIN, "void sendVersion() {", "// a comment with field(x)\nvoid sendVersion() {"),
            (check.MAIN, "message.field(static_cast<int32_t>(moveReport.id));",
             "message.field(\n      static_cast<int32_t>(moveReport.id));"),
            (check.MAIN, "kLedEveryFrames = 2U", "kLedEveryFrames = 4U"),
            (check.COMMANDS, "X -> invalid", "X -> invalid\nX,1 -> invalid"),
        ]
        for path, old, new in cases:
            with self.subTest(change=new):
                self.assertEqual(self.changed(path, old, new), [])


class AgreementTests(unittest.TestCase):
    def setUp(self) -> None:
        self.files = check.read_folder(ROOT)
        self.conq = check.load_conq(ROOT)

    def problems(self, path: str, old: str, new: str) -> str:
        self.assertIn(old, self.files[path])
        files = {**self.files, path: self.files[path].replace(old, new, 1)}
        return "\n".join(check.disagreements(files, self.conq))

    def test_the_repo_agrees(self) -> None:
        self.assertEqual(check.disagreements(self.files, self.conq), [])

    def test_what_does_not_match(self) -> None:
        version = f"kProtocolVersion = {check.versions(self.files)[check.MAIN]}"
        self.assertIn("the protocol version differs", self.problems(check.MAIN, version, "kProtocolVersion = 99"))
        self.assertIn("LineResult's numbers [8] have no name in conq's LINE_RESULTS",
                      self.problems(LINE, "kTimedOut = 7,", "kTimedOut = 7,\n  kNew = 8,"))
        self.assertIn("conq's STATES names [2]", self.problems(SAFETY, "kStopped = 2", "kStopped = 1"))
        self.assertIn("[128] have no name in conq's FAULTS", self.problems(check.MAIN, "|= 0x04U", "|= 0x80U"))
        self.assertIn("new enum Mood", self.problems(SAFETY, "enum class DriveState",
                                                     "enum class Mood : uint8_t { kCalm };\nenum class DriveState"))
        self.assertIn("doesn't describe {R}", self.problems(check.README, "| `{R,", "| `{r,"))


class BaseTests(unittest.TestCase):
    """The comparison with a base branch, in a small repository of its own."""

    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        for path, text in check.read_folder(ROOT).items():
            (self.root / path).parent.mkdir(parents=True, exist_ok=True)
            (self.root / path).write_text(text, encoding="utf-8")
        self.version = check.versions(check.read_folder(ROOT))[check.MAIN] or 0
        self.git("init", "-q")
        self.commit("base")
        self.git("branch", "base")

    def git(self, *args: str) -> None:
        subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.invalid", "-c",
                        "commit.gpgsign=false", *args], cwd=self.root, check=True, capture_output=True)

    def commit(self, message: str) -> None:
        self.git("add", "-A")
        self.git("commit", "-q", "-m", message)

    def edit(self, path: str, old: str, new: str) -> None:
        text = (self.root / path).read_text(encoding="utf-8")
        self.assertIn(old, text)
        (self.root / path).write_text(text.replace(old, new, 1), encoding="utf-8")

    def raise_version(self, to: int) -> None:
        for path, before in ((check.MAIN, "kProtocolVersion = "), (check.HOST, "PROTOCOL_VERSION = "),
                             (check.README, "This is protocol version ")):
            self.edit(path, f"{before}{self.version}", f"{before}{to}")

    def test_a_change_needs_a_higher_version(self) -> None:
        self.assertTrue(check.check(self.root, "base")["ok"])
        self.edit(check.MAIN, "kTelemetryEveryFrames = 10U", "kTelemetryEveryFrames = 20U")
        result = check.check(self.root, "base")
        self.assertFalse(result["ok"])
        self.assertIn(f"make this one {self.version + 1}", " ".join(result["problems"]))
        self.raise_version(self.version + 1)
        self.assertTrue(check.check(self.root, "base")["ok"])

    def test_two_changes_cannot_share_a_number(self) -> None:
        """One pull request merged as the next version; the other took the same number."""
        self.raise_version(self.version + 1)
        self.edit(check.MAIN, "Serial.begin(9600)", "Serial.begin(19200)")
        self.commit("the first, merged")
        self.git("branch", "-f", "base")
        self.edit(check.MAIN, "kTelemetryEveryFrames = 10U", "kTelemetryEveryFrames = 20U")
        self.assertIn(f"make this one {self.version + 2}", " ".join(check.check(self.root, "base")["problems"]))

    def test_an_unknown_base_is_a_problem_not_a_pass(self) -> None:
        self.assertFalse(check.check(self.root, "nowhere")["ok"])
        self.assertFalse(check.check(self.root, "--help")["ok"])


if __name__ == "__main__":
    unittest.main()
