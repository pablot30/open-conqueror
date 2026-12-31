"""Unit tests for scripts/apidocs.py: the interface comments follow the form in
docs/coding.md (decision 0019). The XML tests run everywhere; the Doxygen
tests run where Doxygen is installed, as in CI's firmware job."""

import shutil
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import apidocs  # noqa: E402

PARAM_A = ("<parameterlist kind=\"param\"><parameteritem><parameternamelist><parametername direction=\"in\">a</parametername>"
           "</parameternamelist><parameterdescription><para>A number.</para></parameterdescription>"
           "</parameteritem></parameterlist>")
RETURN = "<simplesect kind=\"return\"><para>The result.</para></simplesect>"
REQ = "<simplesect kind=\"par\"><title>Requirements</title><para>S1</para></simplesect>"


def function(name: str, brief: str = "", details: str = "", returns: str = "int",
             params: tuple = ("a",)) -> str:
    param_xml = "".join(f"<param><type>int</type><declname>{p}</declname></param>" for p in params)
    return (f'<memberdef kind="function" id="f_{name}" prot="public" static="no">'
            f"<type>{returns}</type><name>{name}</name>{param_xml}"
            f"<briefdescription>{brief}</briefdescription>"
            f"<detaileddescription><para>{details}</para></detaileddescription>"
            f'<location file="unit/src/x.h" line="7"/></memberdef>')


def compound(members: str, kind: str = "class", brief: str = "<para>A thing.</para>") -> str:
    return (f'<?xml version="1.0"?><doxygen><compounddef id="c" kind="{kind}" prot="public">'
            f"<compoundname>oc::Thing</compoundname><briefdescription>{brief}</briefdescription>"
            f"<detaileddescription></detaileddescription>"
            f'<sectiondef kind="public-func">{members}</sectiondef>'
            f'<location file="unit/src/x.h" line="3"/></compounddef></doxygen>')


class XmlTests(unittest.TestCase):
    def problems(self, xml: str) -> list:
        folder = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, folder, ignore_errors=True)
        (folder / "c.xml").write_text(xml, encoding="utf-8")
        return apidocs.xml_problems(folder)

    def test_a_function_that_follows_the_form_passes(self) -> None:
        good = function("add", "<para>Adds.</para>", PARAM_A + RETURN + REQ)
        self.assertEqual(self.problems(compound(good)), [])

    def test_a_missing_purpose_fails(self) -> None:
        # Only an @param, an @return and an @req: none of them is a purpose.
        problems = self.problems(compound(function("add", "", PARAM_A + RETURN + REQ)))
        self.assertEqual(problems, ["unit/src/x.h:7: oc::Thing::add: no purpose"])

    def test_a_missing_param_fails(self) -> None:
        problems = self.problems(compound(function("add", "<para>Adds.</para>", PARAM_A + RETURN,
                                                   params=("a", "b"))))
        self.assertEqual(problems, ["unit/src/x.h:7: oc::Thing::add: no @param for b"])

    def test_a_missing_return_fails(self) -> None:
        problems = self.problems(compound(function("add", "<para>Adds.</para>", PARAM_A)))
        self.assertEqual(problems, ["unit/src/x.h:7: oc::Thing::add: no @return"])

    def test_void_functions_need_a_return_too(self) -> None:
        for returns in ("void", "static void", "inline void"):
            with self.subTest(returns=returns):
                member = function("set", "<para>Sets.</para>", PARAM_A, returns=returns)
                self.assertEqual(self.problems(compound(member)), ["unit/src/x.h:7: oc::Thing::set: no @return"])

    def test_constructors_need_no_return(self) -> None:
        for returns in ("", "explicit"):
            with self.subTest(returns=returns):
                member = function("Thing", "<para>Makes one.</para>", PARAM_A, returns=returns)
                self.assertEqual(self.problems(compound(member)), [])

    def test_a_param_without_its_direction_fails(self) -> None:
        details = PARAM_A.replace(' direction="in"', "") + RETURN
        problems = self.problems(compound(function("add", "<para>Adds.</para>", details)))
        self.assertEqual(problems, ["unit/src/x.h:7: oc::Thing::add: @param a doesn't say [in], [out] or [in,out]"])

    def test_an_undocumented_type_fails(self) -> None:
        problems = self.problems(compound("", brief=""))
        self.assertEqual(problems, ["unit/src/x.h:3: oc::Thing: no purpose"])

    def test_undocumented_members_and_enum_values_fail(self) -> None:
        members = ('<memberdef kind="variable" id="v" prot="public"><type>int</type><name>speed</name>'
                   '<briefdescription></briefdescription><detaileddescription></detaileddescription>'
                   '<location file="unit/src/x.h" line="9"/></memberdef>'
                   '<memberdef kind="enum" id="e" prot="public"><name>State</name>'
                   '<enumvalue id="e1" prot="public"><name>kOn</name><briefdescription><para>On.</para>'
                   '</briefdescription></enumvalue>'
                   '<enumvalue id="e2" prot="public"><name>kOff</name><briefdescription></briefdescription>'
                   '</enumvalue><briefdescription><para>A state.</para></briefdescription>'
                   '<location file="unit/src/x.h" line="11"/></memberdef>')
        problems = self.problems(compound(members, kind="namespace", brief=""))
        self.assertEqual(problems, ["unit/src/x.h:9: oc::Thing::speed: no purpose",
                                    "unit/src/x.h:11: oc::Thing::State::kOff: no purpose"])

    def test_private_members_and_source_files_are_skipped(self) -> None:
        private = function("hidden").replace('prot="public"', 'prot="private"')
        in_source = function("helper").replace("unit/src/x.h", "unit/src/x.cpp")
        self.assertEqual(self.problems(compound(private + in_source)), [])


class StyleTests(unittest.TestCase):
    def problems(self, text: str) -> list:
        folder = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, folder, ignore_errors=True)
        header = folder / "x.h"
        header.write_text(text, encoding="utf-8")
        return apidocs.style_problems(header, "x.h")

    def test_blocks_and_plain_comments_pass(self) -> None:
        self.assertEqual(self.problems("/**\n * A.\n *\n * @req S1\n */\nint a;  /**< B. */\n"
                                       "/** C. */\nint c;  // a plain note\n"), [])

    def test_other_doxygen_styles_fail(self) -> None:
        for line in ("/// A.", "  //! A.", "int a;  ///< A.", "int a;  //!< A.", "/*! A. */"):
            with self.subTest(line=line):
                self.assertEqual(self.problems(f"int b;\n{line}\n"), ["x.h:2: not a /** ... */ comment"])

    def test_a_block_line_without_its_asterisk_fails(self) -> None:
        self.assertEqual(self.problems("/**\n * A.\n   More.\n */\n"),
                         ["x.h:3: a comment line without its leading *"])


DOXYGEN = shutil.which("doxygen")

GOOD = """/**
 * @file
 * A header that follows the form.
 */
#ifndef GOOD_H
#define GOOD_H
namespace oc {
/**
 * The largest step, in mm.
 */
const int kMaxStepMm = 10;
/**
 * Adds two numbers.
 * @param[in] a  First, 0 to 10.
 * @param[in] b  Second, 0 to 10.
 * @return The sum, 0 to 20.
 * @pre Call it after setup.
 * @req S1, S3
 * @timing Call it every 10 ms frame.
 */
int add(int a, int b);
/**
 * A counter.
 */
class Counter {
 public:
  /**
   * Counts one more.
   * @return Nothing.
   */
  void tick();
  /**
   * How many so far.
   * @return The count.
   */
  int count() const { return count_; }
 private:
  int count_ = 0;
};
}  // namespace oc
#endif
"""

BAD = """#ifndef BAD_H
#define BAD_H
namespace oc {
/**
 * @param[in] a  A number.
 * @return Its double.
 */
int noPurpose(int a);
/**
 * Adds two numbers.
 * @param[in] a  First.
 * @return The sum.
 */
int noParam(int a, int b);
/**
 * Doubles a number.
 * @param[in] a  A number.
 */
int noReturn(int a);
int undocumented(int a);
}  // namespace oc
#endif
"""


@unittest.skipIf(DOXYGEN is None, "needs Doxygen, as in CI's firmware job")
class DoxygenTests(unittest.TestCase):
    def run_on(self, **headers: str) -> dict:
        folder = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, folder, ignore_errors=True)
        paths = []
        for name, text in headers.items():
            path = folder / "src" / f"{name}.h"
            path.parent.mkdir(exist_ok=True)
            path.write_text(text, encoding="utf-8")
            paths.append(path)
        result = apidocs.check(paths, folder / "out", folder)
        print("\n" + apidocs.as_text(result))  # shows the failing examples in CI's log
        return result

    def test_a_header_that_follows_the_form_passes(self) -> None:
        result = self.run_on(good=GOOD)
        self.assertEqual(result["problems"], [])
        self.assertTrue(result["ok"])
        self.assertTrue((Path(result["html"])).name == "index.html")

    def test_each_missing_part_fails(self) -> None:
        result = self.run_on(bad=BAD)
        self.assertFalse(result["ok"])
        text = "\n".join(result["problems"])
        self.assertIn("oc::noPurpose: no purpose", text)
        self.assertIn("oc::noParam: no @param for b", text)
        self.assertIn("oc::noReturn: no @return", text)
        self.assertIn("oc::undocumented: no purpose", text)

    def test_a_doxygen_warning_fails(self) -> None:
        result = self.run_on(good=GOOD.replace("@param[in] b", "@param[in] c"))
        self.assertFalse(result["ok"])
        # Doxygen's own warning, besides this script's "no @param for b".
        self.assertTrue(any("'c'" in p for p in result["problems"]), result["problems"])


if __name__ == "__main__":
    unittest.main()
