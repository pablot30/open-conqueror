# Decisions

Short records of why we chose things, so nobody has to guess later. Add a new file when a decision would be expensive to reverse or surprising to a newcomer. If a decision changes, write a new record rather than rewriting the old one.

| # | Decision | Status |
|---|---|---|
| [0001](0001-stock-hardware-first.md) | Stock hardware first | Accepted |
| [0002](0002-include-app-and-camera.md) | The first goal includes the phone app and camera | Replaced by 0004 |
| [0003](0003-public-from-first-commit.md) | Public from the first commit, under Apache-2.0 | Accepted, but publishing moved by 0005 |
| [0004](0004-own-protocol-and-control-page.md) | Our own protocol and control page, not the stock app | Accepted, camera firmware's timing changed by 0018 |
| [0005](0005-publish-with-first-working-firmware.md) | Publish once our first firmware works on the robot | Accepted |
| [0006](0006-walking-skeleton-first.md) | A walking skeleton first, everything else when it's needed | Accepted |
| [0007](0007-testing-releases-and-traceability.md) | How we test, release and trace our software | Accepted, versions extended by 0012 |
| [0008](0008-architecture.md) | The architecture: roles, layers, units, host side and diagnostics | Accepted |
| [0009](0009-issues-branches-and-commits.md) | Issues, branch names and commit messages | Accepted |
| [0010](0010-agents-md.md) | The agent rules live in AGENTS.md | Accepted |
| [0011](0011-wifi-dongle.md) | A UNO R4 WiFi as the computer's Wi-Fi dongle | Accepted, then parked the same day |
| [0012](0012-versions-and-a-stable-main.md) | Versions for units, components and releases, and a stable `main` | Accepted, comment-only changes need no version since 0019 |
| [0013](0013-review-by-the-other-vendor.md) | Every pull request is reviewed by the other vendor's model | Accepted, PR size guideline dropped by 0015, merging changed by 0017 |
| [0014](0014-our-own-modes.md) | Our own modes, with the stock robot as a starting point | Accepted |
| [0015](0015-roles-and-rhythm.md) | Roles and a weekly rhythm for working with AI agents | Accepted, rhythm replaced by 0016, builders paused by 0017 |
| [0016](0016-a-lighter-rhythm.md) | A lighter rhythm for the scheduled agents | Accepted, builders paused by 0017 |
| [0017](0017-who-merges-what.md) | Who merges what, and where work starts | Accepted |
| [0018](0018-camera-board-in-parallel.md) | The camera board is built in parallel | Accepted |
| [0019](0019-interface-comments.md) | Interface comments in a fixed form, checked in CI | Accepted |
