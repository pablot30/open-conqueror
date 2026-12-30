"""Unit tests for scripts/sourcediff.py and the unit version check in dev.py
(decisions 0012 and 0019): a change to comments alone needs no new version,
a change to code does."""

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import dev  # noqa: E402
import sourcediff  # noqa: E402

HEADER = """// A unit.
#ifndef X_H
#define X_H
/// Adds one.
/// @param a  A number.
int addOne(int a);  // trailing
const char* kName = "x";
#endif
"""


class SameCodeTests(unittest.TestCase):
    def same(self, old: str, new: str, path: str = "x.h") -> bool:
        return sourcediff.same_code(old, new, path)

    def test_comment_changes_are_not_code(self) -> None:
        new = HEADER.replace("/// Adds one.", "/// Adds one to a number.\n/// More detail.")
        new = new.replace("// trailing", "/* a block\n   comment */")
        self.assertTrue(self.same(HEADER, new))

    def test_whitespace_changes_are_not_code(self) -> None:
        self.assertTrue(self.same(HEADER, HEADER.replace("int addOne(int a);", "int  addOne(int a);   ")))
        self.assertTrue(self.same(HEADER, HEADER.replace("\n", "\r\n").replace("\r\n", "\n")))

    def test_code_changes_are_code(self) -> None:
        self.assertFalse(self.same(HEADER, HEADER.replace("int a)", "long a)")))
        self.assertFalse(self.same(HEADER, HEADER.replace('"x"', '"y"')))
        self.assertFalse(self.same(HEADER, HEADER + "int more;\n"))

    def test_joining_preprocessor_lines_is_code(self) -> None:
        self.assertFalse(self.same("#define A 1\nint x;\n", "#define A 1 int x;\n"))

    def test_comment_markers_inside_string_literals_are_code(self) -> None:
        self.assertFalse(self.same('const char* s = "a // b";\n', 'const char* s = "a // c";\n'))
        self.assertFalse(self.same('const char* s = "a /* b */";\n', 'const char* s = "a /* c */";\n'))
        self.assertFalse(self.same('const char* s = "q\\" // b";\n', 'const char* s = "q\\" // c";\n'))

    def test_whitespace_inside_string_literals_is_code(self) -> None:
        self.assertFalse(self.same('const char* s = "a  b";\n', 'const char* s = "a b";\n'))

    def test_comment_markers_inside_character_literals_are_code(self) -> None:
        self.assertFalse(self.same("char c = '/'; char d = '/';\n", "char c = '/'; char d = '*';\n"))
        self.assertTrue(self.same("char c = '\"'; // a\n", "char c = '\"'; // b\n"))

    def test_raw_string_literals_are_code(self) -> None:
        self.assertFalse(self.same('auto s = R"(a // b)";\n', 'auto s = R"(a // c)";\n'))
        self.assertFalse(self.same('auto s = R"x(a )" // b)x";\n', 'auto s = R"x(a )" // c)x";\n'))

    def test_a_backslash_continues_a_line_comment(self) -> None:
        # As the compiler reads it: the next line is part of the comment.
        old = "// note \\\nint x;\n"
        self.assertTrue(self.same(old, "// note \\\nint y;\n"))
        self.assertFalse(self.same(old, "// note\nint x;\n"))

    def test_a_backslash_joins_lines_before_comments_are_found(self) -> None:
        # The compiler joins the lines first: "*\\" then "/" closes the
        # comment, so the code after it is code.
        old = "/* note *\\\n/ int value = 1; /* tail */\n"
        self.assertFalse(self.same(old, old.replace("1;", "2;")))
        self.assertFalse(self.same("int a = 1; /\\\n/ b\nint c;\n", "int a = 1; /\\\n/ b\nint d;\n"))
        self.assertTrue(self.same("#define A \\\n  1 // x\n", "#define A 1 // y\n"))

    def test_comment_markers_inside_header_names_are_code(self) -> None:
        self.assertFalse(self.same("#include <a//b.h>\n", "#include <a//c.h>\n"))
        self.assertFalse(self.same("#include <a/*b.h>\n", "#include <a/*c.h>\n"))
        self.assertFalse(self.same("#if __has_include(<a//b.h>)\n#endif\n", "#if __has_include(<a//c.h>)\n#endif\n"))
        self.assertTrue(self.same("#include <a.h> // x\n", "#include <a.h> // y\n"))

    def test_spaces_inside_header_names_are_code(self) -> None:
        self.assertFalse(self.same("#include <a  b.h>\n", "#include <a b.h>\n"))
        self.assertFalse(self.same("int a;\n#include <a\tb.h>\n", "int a;\n#include <a b.h>\n"))
        self.assertFalse(self.same("#if __has_include(<a  b.h>)\n#endif\n", "#if __has_include(<a b.h>)\n#endif\n"))
        self.assertTrue(self.same("#include  <a.h>\nbool c = a <  b;\n", "#include <a.h>\nbool c = a < b;\n"))

    def test_doubt_means_code(self) -> None:
        # An unterminated comment or literal, or a digit separator.
        self.assertFalse(self.same("/* open\n", "/* open more\n"))
        self.assertFalse(self.same('const char* s = "open\n', 'const char* s = "open // x\n'))
        self.assertFalse(self.same("int n = 1'000; // a\n", "int n = 1'000; // b\n"))
        # A raw string literal where a backslash ends a line.
        self.assertFalse(self.same('auto s = R"(a\\\nb)"; // a\n', 'auto s = R"(a\\\nb)"; // b\n'))

    def test_other_files_must_be_identical(self) -> None:
        self.assertTrue(self.same("a b", "a b", "notes.txt"))
        self.assertFalse(self.same("a // b", "a // c", "notes.txt"))


GIT = shutil.which("git")


@unittest.skipIf(GIT is None, "needs git")
class UnbumpedUnitsTests(unittest.TestCase):
    """dev.py units --base on a small made-up repo."""

    def setUp(self) -> None:
        self.root = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.root, ignore_errors=True)
        self.unit = self.root / "firmware" / "uno" / "services" / "x"
        (self.unit / "src").mkdir(parents=True)
        (self.unit / "src" / "x.h").write_text(HEADER, encoding="utf-8")
        (self.unit / "src" / "x.cpp").write_text('#include "x.h"\nint addOne(int a) { return a + 1; }\n',
                                                 encoding="utf-8")
        self.set_version("0.1.0")
        self.git("init", "--quiet", "--initial-branch=main")
        self.commit("first")

    def git(self, *args: str) -> None:
        subprocess.run([GIT, "-c", "user.name=test", "-c", "user.email=test@example.invalid",
                        "-c", "commit.gpgsign=false", *args], cwd=self.root, check=True, capture_output=True)

    def commit(self, message: str) -> None:
        self.git("add", "--all")
        self.git("commit", "--quiet", "--allow-empty", "-m", message)

    def set_version(self, version: str) -> None:
        (self.unit / "library.properties").write_text(f"name=x\nversion={version}\n", encoding="utf-8")

    def problems(self, version: str = "0.1.0") -> list:
        unit = {"name": "x", "path": "firmware/uno/services/x", "version": version}
        return dev.unbumped_units([unit], "main", self.root)

    def edit(self, name: str, old: str, new: str) -> None:
        path = self.unit / "src" / name
        path.write_text(path.read_text(encoding="utf-8").replace(old, new), encoding="utf-8")

    def test_no_change_needs_no_version(self) -> None:
        self.assertEqual(self.problems(), [])

    def test_a_comment_only_change_needs_no_version(self) -> None:
        self.edit("x.h", "/// Adds one.", "/// Adds one to a number, which may be negative.")
        self.edit("x.cpp", "int addOne", "// Defined here.\nint addOne")
        self.assertEqual(self.problems(), [])
        self.commit("comments")  # committed or not, the same answer
        self.assertEqual(self.problems(), [])

    def test_a_code_change_needs_a_new_version(self) -> None:
        self.edit("x.cpp", "a + 1", "a + 2")
        self.assertEqual(len(self.problems()), 1)
        self.assertIn("version is still 0.1.0", self.problems()[0])
        self.assertEqual(self.problems(version="0.1.1"), [])

    def test_a_code_change_hidden_among_comment_changes_needs_a_new_version(self) -> None:
        self.edit("x.h", "/// Adds one.", "/// Adds one, always.")
        self.edit("x.h", '"x"', '"y"')
        self.assertEqual(len(self.problems()), 1)

    def test_a_change_inside_a_literal_that_looks_like_a_comment_needs_a_new_version(self) -> None:
        self.edit("x.h", '"x"', '"x // not a comment"')
        self.commit("literal")
        self.edit("x.h", '"x // not a comment"', '"x // still not a comment"')
        self.assertEqual(len(self.problems()), 1)

    def test_a_new_or_removed_file_needs_a_new_version(self) -> None:
        self.git("checkout", "--quiet", "-b", "work")
        (self.unit / "src" / "y.h").write_text("// Only a comment.\n", encoding="utf-8")
        self.commit("new file")
        self.assertEqual(len(self.problems()), 1)
        (self.unit / "src" / "y.h").unlink()
        (self.unit / "src" / "x.cpp").unlink()
        self.commit("removed files")
        self.assertEqual(len(self.problems()), 1)


if __name__ == "__main__":
    unittest.main()
