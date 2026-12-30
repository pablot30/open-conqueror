# 0019: Interface comments in a fixed form, checked in CI

**Date:** 2026-12-30. **Status:** accepted. Adds to [0012](0012-versions-and-a-stable-main.md).

## Context

A person diagnosing a fault should be able to read what a function does, with its units and ranges, without reading its code ([#104](https://github.com/pablot30/open-conqueror/issues/104)). The units' headers had good prose comments, but in no fixed form, some functions had none, and no tool checked them. On 2026-12-21 the maintainer chose a form and `safety` as the first unit to try it on ([#117](https://github.com/pablot30/open-conqueror/issues/117), [#124](https://github.com/pablot30/open-conqueror/issues/124)). On 2026-12-30, after reading a sample with `///` comments and no `@return` on `void` functions, the maintainer asked for block comments and for the output to always be stated, and approved the form below.

Under [0012](0012-versions-and-a-stable-main.md), any change to a unit's `src/` needed a new version, even one that only touched comments.

## Decision

- **The form:** Doxygen `/** ... */` blocks in the header, with a purpose, `@param[in]` or `@param[out]` with units and ranges, `@return` on every function, `void` ones included, and `@req`, `@pre` and `@timing` where they apply. [Interface comments](../coding.md) describes it, with an example.
- **The check:** `python scripts/dev.py apidocs` runs Doxygen on a list of finished units, writes pages to `build/apidocs/`, and fails on any warning or missing part. CI runs it in the firmware job. Whether a comment is true, and whether an `@pre` is missing, is the reviewer's job.
- **One unit first:** only `safety` is listed. The maintainer decides whether other units, and the Python code, follow.
- **Versions:** a change to comments and whitespace alone needs no new unit version. `dev.py units --base` ignores it, and asks for a new version when in doubt.

## Options for the comment style

Doxygen reads both `///` lines and `/** ... */` blocks, so neither is more correct. The block was chosen because the maintainer, who reads these comments, uses it at work.

## Consequences

- Doxygen joins the tools, optional on a computer since CI runs it ([tools](../tools.md)).
- The pages aren't published anywhere: they are built locally and in CI.
