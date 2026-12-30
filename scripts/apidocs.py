"""Interface pages for the firmware units, and a check that their comments
follow the form in docs/coding.md (decision 0019).

Used by `python scripts/dev.py apidocs`. Doxygen reads the listed units'
headers and writes HTML for people and XML for this script. The run fails on
any Doxygen warning but one, on any public declaration without a purpose, on a
function without an @return or an @param with its direction for each
parameter, and on comments that aren't /** ... */ blocks.
"""

from __future__ import annotations

import re
import shutil
import subprocess
import xml.etree.ElementTree as ElementTree
from pathlib import Path
from typing import Any

INSTALL_HINT = ("Doxygen not found. Install it with `brew install doxygen` on macOS, your distro's "
                "`doxygen` package on Linux, or `winget install DimitriVanHeesch.Doxygen` on Windows. "
                "See docs/tools.md.")
HEADER_SUFFIXES = (".h", ".hpp")
# Words that can come before a function's return type without being the type.
QUALIFIERS = {"static", "inline", "constexpr", "virtual", "explicit", "extern", "friend"}
# Parts of a comment that aren't its purpose.
NOT_PURPOSE = {"parameterlist", "simplesect", "title"}
# Members the form doesn't cover: friends, and include guards and other macros.
SKIPPED_KINDS = {"friend", "define"}
# Doxygen's other comment styles: ///, //!, and /*! blocks.
OTHER_STYLE = re.compile(r"^\s*//[/!]|//[/!]<|/\*!")
# The form asks for an @return on void functions too, which Doxygen warns about.
VOID_RETURN = re.compile(r"found documented return type for \S+ that does not return anything")

SETTINGS = {
    "PROJECT_NAME": '"open-conqueror"',
    "INPUT_ENCODING": "UTF-8",
    "FILE_PATTERNS": "*.h *.hpp",
    "RECURSIVE": "NO",
    # Every public declaration goes into the XML, documented or not, so this
    # script sees what is missing; private ones stay out.
    "EXTRACT_ALL": "YES",
    "EXTRACT_PRIVATE": "NO",
    "EXTRACT_STATIC": "NO",
    "EXTRACT_ANON_NSPACES": "NO",
    "JAVADOC_AUTOBRIEF": "YES",
    "ALIASES": '"req=@par Requirements^^" "timing=@par Timing^^"',
    "QUIET": "YES",
    "WARNINGS": "YES",
    "WARN_IF_UNDOCUMENTED": "YES",
    "WARN_IF_DOC_ERROR": "YES",
    "WARN_NO_PARAMDOC": "YES",
    "WARN_FORMAT": '"$file:$line: $text"',
    "FULL_PATH_NAMES": "YES",
    "GENERATE_HTML": "YES",
    "HTML_OUTPUT": "html",
    "GENERATE_XML": "YES",
    "XML_OUTPUT": "xml",
    "XML_PROGRAMLISTING": "NO",
    "GENERATE_LATEX": "NO",
    "SOURCE_BROWSER": "NO",
    "HAVE_DOT": "NO",
}


def quoted(path: Path) -> str:
    return '"' + path.as_posix() + '"'


def doxyfile(headers: list[Path], out: Path, strip: Path) -> str:
    """Doxygen's settings, written for each run so they can't drift."""
    settings = dict(SETTINGS)
    settings["INPUT"] = " ".join(quoted(h) for h in headers)
    settings["OUTPUT_DIRECTORY"] = quoted(out)
    settings["STRIP_FROM_PATH"] = quoted(strip)
    settings["WARN_LOGFILE"] = quoted(out / "warnings.txt")
    return "".join(f"{key} = {value}\n" for key, value in settings.items())


def text_of(element: ElementTree.Element | None, skip: set[str] = frozenset()) -> str:
    """The text inside an element, leaving out the subtrees in skip."""
    if element is None:
        return ""
    parts = [element.text or ""]
    for child in element:
        if child.tag not in skip:
            parts.append(text_of(child, skip))
        parts.append(child.tail or "")
    return "".join(parts).strip()


def has_purpose(element: ElementTree.Element) -> bool:
    return bool(text_of(element.find("briefdescription"), NOT_PURPOSE)
                or text_of(element.find("detaileddescription"), NOT_PURPOSE))


def where(element: ElementTree.Element) -> str:
    location = element.find("location")
    if location is None:
        return "?"
    return f"{location.get('file', '?')}:{location.get('line', '?')}"


def in_headers(element: ElementTree.Element) -> bool:
    location = element.find("location")
    return location is not None and location.get("file", "").lower().endswith(HEADER_SUFFIXES)


def style_problems(header: Path, name: str) -> list[str]:
    """Interface comments that aren't /** ... */ blocks with a * on each line."""
    problems = []
    in_block = False
    for number, line in enumerate(header.read_text(encoding="utf-8").splitlines(), start=1):
        if in_block:
            if not line.lstrip().startswith("*"):
                problems.append(f"{name}:{number}: a comment line without its leading *")
            in_block = "*/" not in line
        elif OTHER_STYLE.search(line):
            problems.append(f"{name}:{number}: not a /** ... */ comment")
        elif "/**" in line:
            in_block = "*/" not in line.partition("/**")[2]
    return problems


def has_return_type(member: ElementTree.Element) -> bool:
    """True for every function but constructors and destructors, void ones included."""
    return any(w not in QUALIFIERS for w in text_of(member.find("type")).split())


def function_problems(member: ElementTree.Element, name: str) -> list[str]:
    details = member.find("detaileddescription")
    documented: dict[str, str | None] = {}
    has_return = False
    if details is not None:
        for parameters in details.iter("parameterlist"):
            if parameters.get("kind") == "param":
                documented.update({text_of(n): n.get("direction") for n in parameters.iter("parametername")})
        has_return = any(s.get("kind") == "return" for s in details.iter("simplesect"))
    problems = []
    for param in member.findall("param"):
        declname = param.findtext("declname")
        if declname and declname not in documented:
            problems.append(f"{where(member)}: {name}: no @param for {declname}")
        elif declname and documented[declname] is None:
            problems.append(f"{where(member)}: {name}: @param {declname} doesn't say [in], [out] or [in,out]")
    if has_return_type(member) and not has_return:
        problems.append(f"{where(member)}: {name}: no @return")
    return problems


def member_problems(member: ElementTree.Element, scope: str) -> list[str]:
    name = f"{scope}::{member.findtext('name')}" if scope else (member.findtext("name") or "?")
    problems = [] if has_purpose(member) else [f"{where(member)}: {name}: no purpose"]
    if member.get("kind") == "function":
        problems += function_problems(member, name)
    if member.get("kind") == "enum":
        for value in member.findall("enumvalue"):
            if value.get("prot", "public") == "public" and not has_purpose(value):
                problems.append(f"{where(member)}: {name}::{value.findtext('name')}: no purpose")
    return problems


def xml_problems(xml_dir: Path) -> list[str]:
    """Public declarations in the headers that don't follow the form."""
    problems: list[str] = []
    seen: set[str] = set()
    for path in sorted(xml_dir.glob("*.xml")):
        if path.name == "index.xml":
            continue
        root = ElementTree.parse(path).getroot()
        for compound in root.iter("compounddef"):
            kind = compound.get("kind")
            scope = compound.findtext("compoundname") or ""
            if kind in ("class", "struct", "union"):
                if compound.get("prot", "public") != "public" or not in_headers(compound):
                    continue
                if not has_purpose(compound):
                    problems.append(f"{where(compound)}: {scope}: no purpose")
            elif kind == "namespace":
                pass
            elif kind == "file":
                scope = ""
            else:
                continue
            for member in compound.iter("memberdef"):
                member_id = member.get("id", "")
                if (member_id in seen or member.get("prot") != "public"
                        or member.get("kind") in SKIPPED_KINDS or not in_headers(member)):
                    continue
                seen.add(member_id)
                problems += member_problems(member, scope)
    return problems


def doxygen_version(doxygen: str) -> str:
    proc = subprocess.run([doxygen, "--version"], text=True, capture_output=True, check=False)
    return proc.stdout.strip() or "unknown"


def check(headers: list[Path], out: Path, strip: Path, doxygen: str | None = None) -> dict[str, Any]:
    """Runs Doxygen on the headers into out, and checks the form."""
    doxygen = doxygen or shutil.which("doxygen")
    names = [h.relative_to(strip).as_posix() if h.is_relative_to(strip) else h.name for h in headers]
    result: dict[str, Any] = {"ok": False, "headers": names, "problems": []}
    if doxygen is None:
        result["problems"].append(INSTALL_HINT)
        return result
    result["doxygen"] = doxygen_version(doxygen)
    if not headers:
        result["problems"].append("no headers to document")
        return result
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    config = out / "Doxyfile"
    config.write_text(doxyfile(headers, out, strip), encoding="utf-8")
    proc = subprocess.run([doxygen, str(config)], cwd=out, text=True, capture_output=True, check=False)
    warnings_file = out / "warnings.txt"
    warnings = warnings_file.read_text(encoding="utf-8", errors="replace") if warnings_file.exists() else ""
    # Doxygen may repeat a warning; each counts once.
    result["problems"] += list(dict.fromkeys(line.strip() for line in warnings.splitlines()
                                             if line.strip() and not VOID_RETURN.search(line)))
    for header, name in zip(headers, names):
        result["problems"] += style_problems(header, name)
    if proc.returncode != 0:
        result["problems"].append(f"doxygen failed: {(proc.stderr or proc.stdout).strip()[-500:]}")
        return result
    result["problems"] += xml_problems(out / "xml")
    html = out / "html" / "index.html"
    result["html"] = html.relative_to(strip).as_posix() if html.is_relative_to(strip) else html.as_posix()
    result["ok"] = not result["problems"]
    return result


def as_text(result: dict[str, Any]) -> str:
    lines = list(result["problems"])
    if result.get("doxygen"):
        lines.append(f"Doxygen {result['doxygen']}, {len(result['headers'])} header(s): "
                     + ", ".join(result["headers"]))
    if result.get("html"):
        lines.append(f"Pages: {result['html']}")
    lines.append("The comments follow docs/coding.md." if result["ok"]
                 else f"{len(result['problems'])} problem(s).")
    return "\n".join(lines)
