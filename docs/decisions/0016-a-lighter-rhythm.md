# 0016: A lighter rhythm for the scheduled agents

**Date:** 2026-12-29. **Status:** accepted. Replaces the rhythm of [0015](0015-roles-and-rhythm.md); its roles stay.

## Context

After twelve days with the agents of 0015, the maintainer didn't see the value of what ran in the background, and was losing the overall picture: pull requests stayed open without a clear reason why. The facts, from the run log on [#106](https://github.com/pablot30/open-conqueror/issues/106) and the repo:

- **Builders:** the 12 logged nightly runs from 2026-12-18 to 2026-12-29 found nothing to do. Every logged build started from the `ready` label.
- **Researcher:** its first report gave line tracking its calibration sweep ([#122](https://github.com/pablot30/open-conqueror/issues/122)). The second carried the same three requests over, because their sources were blocked.
- **Steward:** it opened #122 and named the missing robot session twice. Its reports had seven sections, and neither mentioned that flash was filling up: line tracking took it from 53.3% to 69.7%, with a limit of 80% (T8).
- **Cost:** about 4% of the plan's weekly limit, read seven hours before the limit reset. What's scarce is the maintainer's attention.

0015 says that if the researcher's and steward's reports aren't read or acted on, their scope is cut first.

## Decision

- **The researcher runs only for an open "Research request:" issue.** It answers once, says what it couldn't verify, and closes the request. No general scan.
- **Builders start from the `ready` label only.** The steward reports a label that started nothing.
- **The steward keeps its Sunday run, with a one-page report:** where the robot stands, with flash and RAM; the biggest risk to the next step; at most three things for the maintainer, each explained in plain words.
- **The review responder doesn't change.**
- **No agent logs its runs on an issue any more.** Each run can be seen at claude.ai/code/routines.

## Consequences

- Agents can't edit the schedules, so the maintainer turns off the researcher's and the builder's. Until then, runs without work stop at once.
- Ideas nobody asked for arrive less often. That's accepted; a research request takes one line.
- Who merges pull requests, and whether the maintainer reviews them, stays as it is until a session about the process.
- In four weeks, a routine that hasn't changed the code or a decision is cut.
