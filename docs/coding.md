# Interface comments

How a unit's header describes what each function does, so a person diagnosing a fault can read it, with units and ranges, without reading the code. Decision [0019](decisions/0019-interface-comments.md) chose this form. It applies to the units listed in `APIDOCS_UNITS` in `scripts/dev.py`: only `safety` for now, until the maintainer decides whether others follow.

## The form

Doxygen `/** ... */` blocks in the header, just before each public declaration, with a `*` at the start of each line. The second asterisk in `/**` matters: Doxygen ignores a plain `/*`.

| Part | When |
|---|---|
| Purpose, in one line | Always |
| `@param[in]`, `@param[out]` or `@param[in,out]`, with unit and range | Always, one for each parameter |
| `@return`, with unit and range | Always. For a `void` function, "Nothing.", and what the caller can't tell from that, where it matters. Constructors have none |
| `@req`, the requirement IDs | When the function directly implements a requirement |
| `@pre`, what must already be true | Only if there's a condition the caller must know |
| `@timing` | Only if it's unusual: it takes noticeably long, or must be called at a fixed rate |

Types, their members and constants get a short `/** ... */` comment, with the unit where there is one. A member or enum value can take it after the declaration instead, as `/**< ... */`. More explanation, such as why something exists, goes after the purpose. An empty ` *` line separates the purpose, the explanation and each kind of tag.

```cpp
/**
 * Asks the robot to drive. The supervisor decides if it does.
 *
 * @param[in] leftPercent   Left track, -100 to 100 % of the allowed maximum.
 *                          Negative is backward.
 * @param[in] rightPercent  Right track, same range.
 * @param[in] nowMs         Current time, in ms since power-on. It may wrap around.
 *
 * @return Nothing. The caller isn't told if the command is ignored.
 *
 * @pre After power-on or a stop, send a neutral command (0, 0) first, or
 *      this is ignored.
 * @pre Both sides are within -100 to 100: the supervisor doesn't clamp them.
 *
 * @req F4, S1, S3, S5
 */
void drive(int8_t leftPercent, int8_t rightPercent, uint32_t nowMs);
```

Take units, ranges and requirement IDs from the code, the unit's README and [requirements](requirements.md), and keep them true when the code changes.

## The check

```
python scripts/dev.py apidocs [--json]
```

It runs Doxygen on the listed units' headers and writes pages to `build/apidocs/html/index.html`. CI keeps them for 14 days as the artifact `apidocs-<commit>` of each run, so they can be read without installing Doxygen. It fails on any public declaration without a purpose, a function without an `@return` or without an `@param` and its direction for each parameter, a comment in another style, such as `///`, and any Doxygen warning. The one warning it ignores is about an `@return` on a `void` function, which this form asks for. CI runs it in the firmware job. To install Doxygen, see [tools](tools.md#doxygen-optional).

No tool can tell whether a comment is true, or whether an `@pre` is missing: the reviewer checks those (`AGENTS.md`, "Code Review Rules").

## Versions

A change to comments and whitespace alone needs no new unit version: `dev.py units --base` ignores it. Comment markers inside string and character literals are code. When the check can't be sure, it asks for a new version.
