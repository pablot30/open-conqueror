"""Whether a change to a C or C++ file touches only comments and whitespace.

Used by `python scripts/dev.py units --base`: a unit needs a new version when
its code changes, but not when only its comments do (decision 0019). When in
doubt, such as a literal or comment that doesn't end, it says the code changed.
"""

from __future__ import annotations

import re

C_SUFFIXES = (".h", ".hpp", ".c", ".cpp", ".cc", ".ino")
# What may stand just before the quote of a raw string literal, such as R"(...)".
RAW_PREFIX = re.compile(r"(?:^|[^\w])(?:u8|u|U|L)?R$")
RAW_OPENING = re.compile(r'"([^()\\\s]{0,16})\(')
WHITESPACE = re.compile(r"\s+")
# A backslash that ends a line joins it to the next, before comments are found.
SPLICE = re.compile(r"\\\r?\n")
RAW_QUOTE = re.compile(r'R"')
# A line, comments already removed, that has opened a header name such as
# <a//b.h>, where // and /* aren't comments.
HEADER_NAME_START = (r"(?:^[^\S\n]*(?:#|%:)[^\S\n]*(?:include|include_next|import)"
                     r"|__has_include(?:_next)?[^\S\n]*\()[^\S\n]*<")
OPEN_HEADER_NAME = re.compile(HEADER_NAME_START + r"[^>]*$")
# A header name with a space in it, such as <a  b.h>: each space counts there.
SPACED_HEADER_NAME = re.compile(HEADER_NAME_START + r"[^>\n]*[^\S\n]", re.MULTILINE)


def squeeze(code: str) -> str:
    """A run of whitespace becomes one line break if it holds one, so
    preprocessor lines stay apart, and one space otherwise."""
    return WHITESPACE.sub(lambda m: "\n" if "\n" in m.group(0) else " ", code)


def line_comment_end(text: str, start: int) -> int:
    """The index of the line break that ends a // comment. A backslash just
    before a line break continues the comment on the next line."""
    j = start + 2
    while j < len(text) and text[j] != "\n":
        if text[j] == "\\" and text[j + 1:j + 2] == "\n":
            j += 2
        elif text[j] == "\\" and text[j + 1:j + 3] == "\r\n":
            j += 3
        else:
            j += 1
    return j


def literal_end(text: str, start: int, quote: str) -> int | None:
    """The index just past a string or character literal, or None if it
    doesn't end on its line."""
    j = start + 1
    while j < len(text):
        if text[j] == "\\":
            j += 2
        elif text[j] == quote:
            return j + 1
        elif text[j] == "\n":
            return None
        else:
            j += 1
    return None


def raw_literal_end(text: str, start: int) -> int | None:
    """The index just past a raw string literal whose quote is at start."""
    opening = RAW_OPENING.match(text, start)
    if opening is None:
        return None
    closing = ")" + opening.group(1) + '"'
    end = text.find(closing, opening.end())
    return None if end < 0 else end + len(closing)


def code_only(text: str) -> str | None:
    """The text without its comments, each replaced by a space, and with
    whitespace squeezed outside string and character literals. None when the
    text can't be read with certainty."""
    if SPLICE.search(text):
        # The compiler joins the lines first, so a comment can open or close
        # across them. Inside a raw string literal it doesn't: there, doubt.
        if RAW_QUOTE.search(text):
            return None
        text = SPLICE.sub("", text)
    literals: list[str] = []  # kept as they are
    code: list[str] = []      # the rest
    pending: list[str] = []
    i, n = 0, len(text)
    while i < n:
        two = text[i:i + 2]
        c = text[i]
        if two in ("//", "/*") and OPEN_HEADER_NAME.search("".join(pending).rsplit("\n", 1)[-1]):
            return None  # inside a header name: doubt
        if two == "//":
            pending.append(" ")
            i = line_comment_end(text, i)
        elif two == "/*":
            end = text.find("*/", i + 2)
            if end < 0:
                return None
            pending.append(" ")
            i = end + 2
        elif c in "\"'":
            if c == '"' and RAW_PREFIX.search(text[max(0, i - 3):i]):
                stop = raw_literal_end(text, i)
            elif c == "'" and i > 0 and text[i - 1].isalnum() and text[i - 1] not in "LuU8":
                return None  # maybe a digit separator, such as 1'000
            else:
                stop = literal_end(text, i, c)
            if stop is None:
                return None
            code += pending
            pending = []
            literals.append(text[i:stop])
            code.append("\0")  # where the literal goes back
            i = stop
        else:
            j = i + 1
            while j < n and text[j] not in "/\"'":
                j += 1
            pending.append(text[i:j])
            i = j
    rest = "".join(code + pending)
    if SPACED_HEADER_NAME.search(rest):
        return None  # squeezing could change the header's name: doubt
    parts = squeeze(rest).strip().split("\0")
    result = [parts[0]]
    for literal, part in zip(literals, parts[1:]):
        result += [literal, part]
    return "".join(result)


def same_code(old: str, new: str, path: str) -> bool:
    """True when two versions of a file differ only in comments and
    whitespace. Files that aren't C or C++ must be identical."""
    if not path.lower().endswith(C_SUFFIXES):
        return old == new
    if "\0" in old or "\0" in new:
        return False
    old_code, new_code = code_only(old), code_only(new)
    return old_code is not None and old_code == new_code
