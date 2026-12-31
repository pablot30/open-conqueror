# Playbook

How we run this project, written down as we go. Each step says **when** it matters, **what** to do and **why**, with what we learned here.

This isn't a blueprint we designed in advance. It grows from what the project actually needed, and it's written so the steps carry over to other hardware projects. Newest steps go at the end.

## 1. Start with the idea and its limits

**When:** before anything else.

**What:** write one sentence that says what the project is. Add goals, a staged roadmap, and a "not now" list.

**Why:** a short "not now" list stopped us buying hardware and adding an RTOS, ROS 2 or AI features before the basics worked. See the [vision](vision.md) and [decision 0001](decisions/0001-stock-hardware-first.md).

## 2. Set up the repository properly before the first commit

**When:** before the first commit, because everything committed stays in the history.

**What:** a license, `.gitattributes` for line endings, `.editorconfig`, a `.gitignore` that keeps out secrets and vendor files, and a commit email that doesn't expose a personal address. On GitHub, also turn on "Keep my email addresses private" before the first merge on the website. Otherwise GitHub writes merge commits under your account's email. We missed this and had to rewrite the history and recreate the repo.

**Why:** check what you're allowed to publish before you publish it. The robot kit came with no license to redistribute its code or manuals, so none of it goes in the repo, and we describe hardware facts in our own words.

## 3. Record decisions when you make them

**When:** whenever a choice would be expensive to reverse or would surprise a newcomer.

**What:** a short record with the context, the decision and its consequences. When a decision changes, write a new record that replaces the old one, rather than editing it.

**Why:** we changed our minds twice in the first week: about the stock phone app, and about when to publish. The records show both the old reasoning and why it changed. See [decisions](decisions/README.md).

## 4. Keep a lab notebook, and say how you know

**When:** from the first measurement.

**What:** dated entries saying how each fact is known: measured, compiled, or only read in the source. Record failures and wrong conclusions too.

**Why:** two of our early conclusions were wrong, and the notebook shows why: [left and right](notebook/2026-11-06-first-sensor-readings.md#left-and-right-match-elegoos-naming), and a prediction from reading code that the robot didn't follow.

## 5. Back up before you change anything, and check the backup's contents

**When:** before the first flash, or any other irreversible change.

**What:** back up the factory state, read it twice, verify it against the device, and look at what's inside.

**Why:** our first EEPROM backup read cleanly twice and still [held the wrong memory](notebook/2026-11-04-backing-up-the-uno.md#the-lesson-a-clean-read-can-still-be-wrong). Reads that repeat aren't the same as reads that are correct.

## 6. Get to know the hardware one piece at a time

**When:** before writing your own firmware.

**What:** identify the parts, then test each sensor alone, then each actuator, with the robot on a stand and a hand near the power switch.

**Why:** small, single-purpose tests give answers you can trust. Agree on conventions first, such as "left means the robot's own left, seen from behind". Use a fixed camera, a clear start signal, and one line of result per step. Each of these came from a test that went wrong. See [motor channels](notebook/2026-11-06-motor-channels.md#what-we-learned-about-testing).

## 7. Only measure what serves a decision

**When:** whenever a task's purpose gets vague.

**What:** ask what decision a measurement will feed. Drop it, or move it to when it's needed, if the answer is "none yet".

**Why:** we planned to film the stock modes as a reference, then realised a phone video couldn't be compared fairly with later measurements, and the backups let us measure the stock firmware whenever we need to. See the [roadmap](roadmap.md#stage-1-order).

## 8. Plan before you build

**When:** before the first line of production code.

**What:** requirements with IDs and a way to check each one. They cover features, technical goals, safety goals derived from hazards, development needs and quality rules. Research the big choices before deciding them.

**Why:** safety and quality are much cheaper to design in than to add later. See the [requirements](requirements.md).

**But:** plan only as far as the next thing that runs. Our stage 2 plan grew into MISRA mappings, MC/DC and signed releases before any firmware existed, and we had to cut it back to a walking skeleton ([0006](decisions/0006-walking-skeleton-first.md)). Keep the full requirements as the target, and pull each one in when an increment needs it.

## 9. Protect the main line

**When:** as soon as the code lives on a shared server.

**What:** changes reach `main` only through reviewed pull requests, with no force pushes, and `main` and release branches can't be deleted. Delete work branches once they're merged, so the branch list shows only live work. If the platform can't enforce this, enforce it locally until it can.

**Why:** GitHub only protects branches on private repos with a paid plan. While the repo was private we used a [pre-push hook](tools.md#repository-setup); since it went public, a GitHub ruleset enforces this and the hook stays as an early warning.

## 10. Keep the computer clean

**When:** every time something gets installed.

**What:** use the system's package manager or a project-local environment, install only what a step needs, and keep a [list of what's installed](tools.md) with how to remove it.

**Why:** a development machine that collects tools nobody remembers becomes impossible to reproduce on another computer, or for another person.

## 11. Run every increment on the real hardware

**When:** at the end of each increment, before starting the next.

**What:** flash it, run its checks on the robot, and write down what happened.

**Why:** the walking skeleton passed every unit test, yet on the robot a MODE press stopped it for only a tenth of a second, because the computer's next drive message started it again. Units tested on their own can't show that. See the [first flash](notebook/2026-11-09-first-flash-of-our-firmware.md).

## 12. Brief people precisely before hands-on steps

**When:** every time someone has to touch or watch the hardware.

**What:** say which part and where it is, what will move and for how long, what to do and when, and what to watch for. Let the test wait for the person's action rather than run on a countdown.

**Why:** two MODE button checks recorded nothing because the request said "press MODE" without saying it meant the button on the board, not the remote's key.

## 13. Keep builds and releases apart

**When:** as soon as code runs on the hardware.

**What:** identify every build by its version and git commit, and end each increment with a test report. Release only what's worth using, after release candidates have proven themselves on the hardware over time.

**Why:** we nearly called the walking skeleton a release. It drove and stopped, but nobody could use it, and it had run on the robot for one evening. See [0007](decisions/0007-testing-releases-and-traceability.md).

## 14. Agree the values before the structure

**When:** before the first big structural decision.

**What:** a short, memorable set of values with an order for when they conflict. Ours: fun to play, safe to fail, simple to grow, open to people and agents. See the [vision](vision.md).

**Why:** they decide how much structure is enough. Without them, every architecture question turns into a matter of taste.

## 15. Settle the architecture before the parts multiply

**When:** before the increment that adds many parts at once.

**What:** one page on which machine does what, the layers, and how units are laid out. Check each idea against more than one field, and keep a list of what waits and why.

**Why:** the walking skeleton didn't need an architecture, but increment 2 adds five devices at once. Our habits came from automotive practice, and robotics, aerospace and web development offered better fits in places, such as priority-based behaviours and a status on every sensor value. See the [architecture](architecture.md).

## 16. Give every change a ticket and a name that says what it is

**When:** as soon as more than one change is in flight.

**What:** an issue for each piece of work, with its reason and requirement IDs; branches named by type and issue, such as `feat/12-frame-and-diagnostics`; pull requests that close their issue; and commit messages in a public format, Conventional Commits. See [0009](decisions/0009-issues-branches-and-commits.md).

**Why:** our first branch names said when a change was made, not what or why. With issues, anyone can follow a change back to its reason. Rename branches before opening pull requests: renaming afterwards closed two of ours.

## 17. Merge stacked pull requests from the bottom

**When:** a pull request builds on another one that isn't merged yet.

**What:** avoid stacks where you can. When you can't, merge the bottom pull request first, delete its branch so GitHub moves the next one onto `main`, and only then merge that.

**Why:** three of ours were merged while the branches below them still existed, so they landed in each other's branches instead of `main`. It took a fourth pull request to bring them home ([#35](https://github.com/pablot30/open-conqueror/pull/35)).

## 18. Keep one copy of every tool

**When:** before relying on how a tool installs its add-ons.

**What:** check what's already installed, and that the tool won't keep a second copy of it. Pin versions in the project, install them once, and have the build check them rather than download its own. List where everything lives and how to remove it.

**Why:** arduino-cli build profiles kept a second copy of every board package, about 1 GB, and an uninstalled IDE had left its own files behind. Nobody noticed until the maintainer asked why. See [tools](tools.md).

## 19. Measure before you fix, under the real load

**When:** something is slow or unreliable, and the cause isn't certain.

**What:** add timing to find where the time goes before changing anything. Test with the load the system will really carry, for minutes rather than seconds, and more than once in a session.

**Why:** our first fix for a slow Wi-Fi link, a filler byte, made it worse. A timing probe then showed each call to the Wi-Fi chip cost 5 ms, and fewer calls cut the delay from 0.3 s to 0.07 s. A test of ours that dropped 11% of messages was overloading the robot, not the link. And a link that ran cleanly in the morning froze in the afternoon. See the [dongle](../firmware/dongle/README.md).

## 20. Check all the docs regularly, not just the ones that change

**When:** once a week, by itself, and before each test report and release candidate.

**What:** a script checks what it can decide: links, IDs, indexes, numbering. An agent reads the rest for contradictions and statements that stopped being true. It fixes the docs that describe today, flags dated records, and opens one small pull request, or nothing if nothing was found. See "Docs check" in [AGENTS.md](../AGENTS.md).

**Why:** a review of the project found three docs that had drifted by hand: a "later" list that CI had already overtaken, a journey four days behind, and a link to a decision a branch didn't have. Pull request review never saw them, because no pull request touched them.

## 21. Keep each issue's checklist true

**When:** whenever a pull request merges or a robot test runs.

**What:** tick the issue's boxes as the work lands, and put the robot results on the issue, with a link to the logs. Keep the raw logs until the increment's test report copies them in.

**Why:** increment 2's IR remote, ultrasonic and heading hold were built, and partly measured on the robot, but the results sat in pull request comments and an ignored `build/` folder, and the issue's boxes stayed empty. Two days later the plan for "next steps" proposed building them again. The maintainer remembered; the records didn't.

## 22. Give the project a steward, not just its changes

**When:** once the processes that guard each change are in place, and the work runs without anyone watching the whole.

**What:** separate the roles: a person who decides, an orchestrator for each working session, builders for whole features, a reviewer from another vendor, and two weekly agents. One searches for what's new, and the other checks the project against its vision and reports. Hard trade-offs go to the person as issues with verified evidence. See [decision 0015](decisions/0015-roles-and-rhythm.md). Two weeks later we made it lighter: research only on request ([0016](decisions/0016-a-lighter-rhythm.md)), and builders paused ([0017](decisions/0017-who-merges-what.md)).

**Why:** after a month away, the maintainer couldn't tell whether the work still served the goal. Every pull request had passed CI and review, yet the weekly docs check had silently stopped, a feature was split so that untested code headed for `main`, and a test result disagreed with its report. Rules that guard each change don't add up to watching the whole.

## 23. Check that every review comment ends somewhere

**When:** as soon as reviews arrive by themselves, and again after each merge.

**What:** follow each comment until it's fixed, refused with a reason, or an issue. Look at merged pull requests too, and don't count "you're right" as an answer. Look back once a month at what the agents got wrong, and change their instructions rather than only the result.

**Why:** a review comment on [#99](https://github.com/pablot30/open-conqueror/pull/99) came four minutes before the merge, and the agent that answers reviews only looked at open pull requests. Another, on [#114](https://github.com/pablot30/open-conqueror/pull/114), was confirmed as a real bug and then left unfixed for four days. See [#118](https://github.com/pablot30/open-conqueror/issues/118).
