# Request #104: Documented interfaces and readable code

Part of the [weekly research report of 2026-12-19](../2026-12-19.md), by the researcher (decision 0015). Sources were read on 2026-12-19.

**In one line:** put a fixed doc comment on every public function, in Doxygen form for C++ and Google form for Python. Check it in CI one unit at a time, with a list of finished units that only grows, and start with `safety`.

Builds on R1 (`docs/research/2026-11-08-code-quality-and-static-analysis.md`), which chose the coding standards and the static checkers. This answer only covers documenting interfaces and readability. **Network limits:** this session couldn't reach barrgroup.com, autosar.org, misra.org.uk, spinroot.com, nasa.gov or doxygen.nl. So everything below about Barr, Power of Ten, JPL, AUTOSAR and MISRA is **unverified**, and Doxygen was read from its own source repository instead of its manual. Measurements were taken on `main` at `261cbbe`, with my own helper scripts that are not in the repo.

## 1. Documenting interfaces

**What the public sources say**

- **Python.** PEP 257 says every exported function and class, and every public method, should have a docstring. The docstring should "summarize its behavior and document its arguments, return value(s), side effects, exceptions raised, and restrictions on when it can be called" [3] (**verified**). Google's guide makes a docstring mandatory for public, non-trivial or non-obvious functions, with `Args:`, `Returns:` and `Raises:` sections. The sections may be left out when "the function's name and signature are informative enough" for a one-line docstring [4] (**verified**). NumPy style covers the same ground with `Parameters` and `----------` headings [5] (**verified**). It is wordier, and its own guide is written for Sphinx.
- **Comments in general.** The C++ Core Guidelines say: "Don't say in comments what can be clearly stated in code" (NL.1), "State intent in comments" (NL.2), and "If the comment and the code disagree, both are likely to be wrong" [6] (**verified**). Google's guide says the same: "never describe the code" [4] (**verified**).
- **Embedded standards (all unverified, sources not readable here).**
  - AUTOSAR C++14 is commonly cited as rule A2-7-3, which asks that every function and type declaration be preceded by documentation.
  - MISRA is commonly cited as forbidding commented-out code.
  - Power of Ten is cited as limiting a function to about 60 lines.
  - The Barr standard has comment rules whose content I couldn't check.

  The next run with those hosts allowed should confirm or drop each of these.

**Recommended form (inference)**

- **C++:** Doxygen `///` comments in the unit's header, where the interface is. A function's comment has these parts:
  - a one-line summary;
  - `@param` for each parameter, with its unit and range;
  - `@return` with its unit and range;
  - `@pre` for what the function assumes;
  - `@post` for side effects and state changes;
  - two project tags defined with Doxygen's `ALIASES` option [1]: `@timing` (how long it may take, and whether it is safe inside the 10 ms frame, T1 and T2) and `@req` (the requirement IDs it serves).

  Doxygen's command table contains `param`, `return`, `pre`, `post`, `invariant`, `warning` and `note` [2] (**verified**).

  Example:

  ```cpp
  /// Accepts a drive command from any source.
  /// @param leftPercent  Left track, -100 to 100 % of the allowed maximum. Negative is backward.
  /// @param rightPercent Right track, same range.
  /// @param nowMs        Time of the command, ms since power-on (millis()).
  /// @pre    Ignored until a neutral command has followed the last stop.
  /// @post   Refreshes the link timeout.
  /// @timing Constant time, never waits. Safe inside the 10 ms frame.
  /// @req    F4, S1, S3, S5
  void drive(int8_t leftPercent, int8_t rightPercent, uint32_t nowMs);
  ```

  Each named constant gets a `///` line with its unit and source. Comments cost no flash or RAM (**inference**: the compiler drops them).
- **Python:** Google style, because it is shorter than NumPy style and Ruff can check it. Type hints carry the types, so `Args:` carries only the meaning, unit and range.

**Tools**

- **Doxygen** reads both C++ and Python. It has `*.py` in its default file patterns and a `PYTHON_DOCSTRING` option [1] (**verified**). It is GPL-2.0, and its master branch reads 1.19.0 [2] (**verified**). Its HTML output can be browsed. In CI it can enforce the form:
  - `WARN_IF_UNDOCUMENTED` warns about undocumented members;
  - `WARN_NO_PARAMDOC` warns about documented functions with no parameter or return documentation;
  - `WARN_AS_ERROR=FAIL_ON_WARNINGS` returns a non-zero exit status at the end of the run [1] (**verified**).

  **Unverified:** whether Doxygen warns about free functions in a namespace or file that has no documentation of its own. A spike settles that.
- **Clang's `-Wdocumentation`** catches comments that no longer match the code. **Measured** here with clang 18.1.3: it flagged `@param rightPrecent` ("did you mean 'rightPercent'?") and `@return` on a `void` function. It can run in the host unit-test build when the compiler is Clang (**inference**).
- **Ruff** with `lint.pydocstyle.convention = "google"` reports missing docstrings (D1xx) and parameters missing from an `Args:` section (D417). **Measured** with Ruff 0.17.8 and its `ruff rule` and `ruff config` help. R1 already recommends Ruff. pydoclint checks more (39 rules against Ruff's 7 `DOC` rules) and has a baseline mode [8] (**verified**, from the maintainer's own page). It can wait.
- **What `docs/tools.md` would gain:**
  - a "Doxygen" entry: install with `brew install doxygen` (macOS), the distro's `doxygen` package (Linux) or winget (Windows, package ID **unverified**), and uninstall the same way;
  - the generated pages go in `build/apidocs/`, and you delete that folder to remove them;
  - CI installs Doxygen with `apt-get`, as it does cppcheck;
  - Ruff goes into the project's virtual environment, and deleting the environment removes it.

## 2. The code as it is

Measured on 97 public declarations in `firmware/**/src/*.h`, and 139 public Python functions in `host/src/conq` and `scripts/` (3 of them are helpers nested inside `robottest.py:run_test`). Function sizes were measured with lizard 1.26.2 on the same files, plus `uno.ino` and `dongle.ino`.

| Measure | C++ (firmware) | Python (host, scripts) |
|---|---|---|
| Public functions with any comment or docstring | 55 / 97 (57%) | 46 / 139 (33%) |
| In the fixed form (Doxygen tags or `Args:`/`Returns:`) | 0 | 0 |
| Comment gives a unit or range | 32 / 97 | not measured |
| Comment names a requirement ID | 7 / 97 (IDs are in the unit READMEs instead) | not measured |
| Ruff docstring findings (Google convention) | — | 146 (53 undocumented functions, 40 undocumented methods) |
| Functions over 40 lines (over 60) | 4 (1) | 4 (1) |
| Numbers used directly instead of named constants | 43 hits in 19 files (a heuristic that ignores 0, 1, 2, 8, 10 and 100) | 16 (Ruff PLR2004) |

**What's already good (verified by reading the code):**

- Most comments state intent rather than repeating the code. For example, `safety.h:33-35` explains why arming exists.
- Units already appear in names: `nowMs`, `millivolts()`, `lastDistanceMm()`.
- Comments that only repeat the code are rare: `uno.ino:177` "Nothing to do." and `safety.cpp:66` "Keep driving."

**Worst gaps:**

- **Long, branchy functions.** CCN is the number of independent paths through a function.
  - `firmware/uno/services/motion/src/motion.cpp:38` `HeadingHold::update`: 72 lines, CCN 21.
  - `scripts/dev.py:266` `build`: 65 lines.
  - `host/src/conq/cli.py:220` `cmd_test`: 56 lines, CCN 30.
  - `host/src/conq/robottest.py:148` `run_test`: 48 lines.
  - `firmware/uno/devices/ir/src/ir.cpp:13` `decodeNec`: 46 lines, CCN 15.
  - `firmware/uno/services/diagnostics/src/diagnostics.cpp:53` `report`: 44 lines.
- **Undocumented interfaces.**
  - `firmware/dongle/services/relay/src/relay.h:56-57, 84-89, 106-108`: only 2 of 15 declarations are commented.
  - `firmware/uno/services/link/src/link.h:55-62`: `MessageWriter`.
  - `firmware/uno/services/battery/src/battery.h:44-45`: `sample(adc)` gives no ADC range, `millivolts()` no meaning.
  - `firmware/uno/services/scheduler/src/scheduler.h:25-26, 39-41`.
  - `host/src/conq/protocol.py`: 4 of 29 functions have docstrings, and this module parses bytes from the robot.
  - `host/src/conq/cli.py`: 3 of 17.
  - `scripts/docscheck.py`: 1 of 11.
- **Numbers used directly.**
  - `led_hw.cpp:47-48` uses pin `4`, though `board.cpp` names its pins.
  - `motion.cpp:21-24` uses `18000` and `36000` (half and full turn), though `gyro.cpp` has `kFullTurn`.
  - The PWM maximum `255` appears at `safety.cpp:72-73`, `board.cpp:25` and `battery.cpp:69-71`.
  - `ir.cpp:25,33-34,38` uses `3`, `66`, `67` and `32` (NEC frame sizes).
  - `protocol.py:236-293` uses field counts for each protocol version.

## 3. Refactoring strategy

**The three options compared (inference, unless marked):**

- **Big-bang pass.** Google gave up on large atomic changes, because merge conflicts and review effort grow with change size. Small, independent changes are easier to review and to diagnose [7] (**verified**). With parallel builders, one sweep would collide with every open branch.
- **Boy scout rule only** (improve what you touch). It never finishes untouched code, and it mixes documentation into feature diffs.
- **A unit at a time with a CI ratchet.** Google prevents backsliding by flagging new uses at review time [7] (**verified**). pydoclint's baseline mode records old violations and then reports only new ones [8] (**verified**). For us, a list of "documented" units in the Doxygen and Ruff configuration that only grows: CI fails on any warning in a listed unit, and new units join the list from their first commit. This fits the per-unit folders (decision 0008) and lets builders work in parallel without conflicts.

**Recommended:** the ratchet, plus the boy scout rule. A pull request that changes a unit's code for a feature also brings that unit up to the standard.

**Unit versions (decision 0012).**

- Today `dev.py units` fails if any file in a unit's `src/` changed without a version bump (`scripts/dev.py:143-165`). So a comment-only pull request must bump today (**verified**).
- A version says what the unit's "interface and behaviour are" (0012), and comments change neither (**inference**).
- Two options for the maintainer:
  - (a) a PATCH bump, which is simple but adds changelog noise;
  - (b) teach `dev.py units` to ignore changes to comments and whitespace only, and record that in a note added to 0012.

  I recommend (b).
- Renaming or splitting a function is a code change, and bumps as usual.

**Codex review.** The reviewer checks each comment against the code, since NL.2 says a wrong comment is worse than none [6], and the existing rule that docs match the code covers it. Keep each pull request to one unit, so a review stays short.

**Order:**

1. `safety`
2. `scheduler`, `link`, `battery`, `diagnostics`, `motion` (services)
3. the devices and `hal`
4. `relay`
5. `uno.ino` last, because many branches touch it

Python in parallel: `protocol.py`, `link.py`, `network.py`, `cli.py`, `robottest.py`, then `scripts/`. Split long functions only in a later pull request with tests, never in the documentation one.

**How a builder does one unit:**

1. Read the README and the tests.
2. Write the doc comments in the header, taking units, ranges and IDs from the code, the README and `docs/requirements.md`. Never guess: mark what is unclear as `@todo` and ask on the issue.
3. Name the numbers used directly.
4. Add the unit to the ratchet list.
5. Run `dev.py apidocs`, the docs generator command proposed in the first issue below (not `dev.py docs`, which is taken). Then run `dev.py test` and `dev.py build`, and confirm that flash and RAM are unchanged.

## 4. Write it down

**`docs/coding.md`, one page:**

- the two comment forms with one example each;
- which tags are required: summary, `@param`/`Args:` with unit and range, `@return`/`Returns:`, `@pre`, `@post` for side effects, `@timing`, `@req`;
- "state intent, never repeat the code";
- every number with a unit gets a named constant;
- functions over about 40 lines get a second look (Google's threshold [4]);
- how to run `dev.py apidocs`;
- the ratchet list.

**Code Review Rules in `AGENTS.md`, two new bullets:**

- "Every public function, type and constant in a unit's header, and every public Python function, has a doc comment in the form of `docs/coding.md`. It gives units, ranges, preconditions, side effects, frame timing and requirement IDs, and matches the code."
- "Numbers with a unit or a hardware meaning are named constants. Comments state intent, not what the code already says."

## Recommendation

For the maintainer to decide:

1. Adopt Doxygen `///` comments with `@timing` and `@req` for C++, and Google-style docstrings for Python, written down in `docs/coding.md` and the Code Review Rules.
2. Check them with Doxygen (`FAIL_ON_WARNINGS`), Clang's `-Wdocumentation` and Ruff's `D` rules, ratcheted one unit at a time.
3. Choose (a) or (b) for comment-only changes and unit versions (I recommend b).
4. Before the guide is final, check the unverified embedded-standard rules with barrgroup.com, autosar.org and spinroot.com allowed.

## First ready-sized issue

**Title:** `docs(safety): document the safety unit's interface and add the API docs check`

**Scope:**

- a `Doxyfile` with `@timing` and `@req` aliases;
- `python scripts/dev.py apidocs`, readable or `--json`, output in `build/apidocs/`;
- a CI step;
- the Doxygen entry in `docs/tools.md`;
- every public declaration in `firmware/uno/services/safety/src/safety.h` documented in the new form;
- a first draft of `docs/coding.md`.

**Acceptance criteria:**

1. `dev.py apidocs` works on macOS, Linux and Windows, and fails if any public declaration in `safety` lacks a summary, parameter or return documentation.
2. A deliberately removed `@param` makes CI fail. This also shows whether Doxygen catches undocumented free functions.
3. Every parameter states its unit and range, and every function states `@timing` and `@req`, using IDs that `dev.py docs` knows.
4. `dev.py build` reports the same flash and RAM as before, and `dev.py test safety` passes.
5. `safety`'s version is handled as the maintainer chose for comment-only changes.
6. `docs/tools.md` says how to install and remove Doxygen on all three systems.

## Sources

1. Doxygen configuration reference, `src/config.xml` (WARN_IF_UNDOCUMENTED, WARN_NO_PARAMDOC, WARN_AS_ERROR, ALIASES, PYTHON_DOCSTRING, FILE_PATTERNS): https://raw.githubusercontent.com/doxygen/doxygen/master/src/config.xml, read 2026-12-19.
2. Doxygen command table, licence and version: https://raw.githubusercontent.com/doxygen/doxygen/master/src/cmdmapper.cpp, https://raw.githubusercontent.com/doxygen/doxygen/master/LICENSE, https://raw.githubusercontent.com/doxygen/doxygen/master/VERSION, read 2026-12-19.
3. PEP 257, Docstring Conventions: https://raw.githubusercontent.com/python/peps/main/peps/pep-0257.rst, read 2026-12-19.
4. Google Python Style Guide, 3.8 and 3.18: https://raw.githubusercontent.com/google/styleguide/gh-pages/pyguide.md, read 2026-12-19.
5. numpydoc style guide: https://raw.githubusercontent.com/numpy/numpydoc/main/doc/format.rst, read 2026-12-19.
6. C++ Core Guidelines, NL.1 to NL.3: https://raw.githubusercontent.com/isocpp/CppCoreGuidelines/master/CppCoreGuidelines.md, read 2026-12-19.
7. Software Engineering at Google, chapter 22, "Large-Scale Changes": https://raw.githubusercontent.com/abseil/abseil.github.io/master/resources/swe-book/html/ch22.html, read 2026-12-19.
8. pydoclint 0.12.0 on PyPI (comparison with Ruff, baseline mode): https://pypi.org/project/pydoclint/, read 2026-12-19.
9. Ruff 0.17.8 built-in rule and configuration help (`ruff rule D417`, `ruff config lint.pydocstyle.convention`), run locally 2026-12-19.
