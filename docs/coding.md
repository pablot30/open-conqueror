# Interface comments

How a unit's header describes what each function does, so a person diagnosing a fault can read it, with units and ranges, without reading the code. Decision [0016](decisions/0016-interface-comments.md) chose this form. It applies to the units listed in `APIDOCS_UNITS` in `scripts/dev.py`: only `safety` for now, until the maintainer decides whether others follow.

## The form

Doxygen `///` comments in the header, just before each public declaration:

| Part | When |
|---|---|
| Purpose, in one line | Always |
| `@param`, with unit and range | Always, if it has inputs |
| `@return`, with unit and range | Always, if it returns something |
| `@req`, the requirement IDs | When the function directly implements a requirement |
| `@pre`, what must already be true | Only if there's a condition the caller must know |
| `@timing` | Only if it's unusual: it takes noticeably long, or must be called at a fixed rate |

Types, their members and constants get a one-line `///` comment, with the unit where there is one. A member or enum value can take it after the declaration instead, as `///<`. More explanation, such as why something exists, goes after the purpose, separated by an empty `///` line.

```cpp
/// Asks the robot to drive. The safety supervisor decides if it does.
/// @param leftPercent   Left track, -100 to 100 %. Negative is backward.
/// @param rightPercent  Right track, same range.
/// @param nowMs         Current time, in ms since power-on.
/// @pre After a stop, send a neutral command (0, 0) first, or this is ignored.
/// @req F4, S1, S3, S5
void drive(int8_t leftPercent, int8_t rightPercent, uint32_t nowMs);
```

Take units, ranges and requirement IDs from the code, the unit's README and [requirements](requirements.md), and keep them true when the code changes.

## The check

```
python scripts/dev.py apidocs [--json]
```

It runs Doxygen on the listed units' headers and writes pages to `build/apidocs/html/index.html`. CI keeps them for 14 days as the artifact `apidocs-<commit>` of each run, so they can be read without installing Doxygen. It fails on any Doxygen warning, and on any public declaration without a purpose, a function without an `@param` for each input, or one without an `@return` for its result. CI runs it in the firmware job. To install Doxygen, see [tools](tools.md#doxygen-optional).

No tool can tell whether a comment is true, or whether an `@pre` is missing: the reviewer checks those (`AGENTS.md`, "Code Review Rules").

## Versions

A change to comments and whitespace alone needs no new unit version: `dev.py units --base` ignores it. Comment markers inside string and character literals are code. When the check can't be sure, it asks for a new version.
