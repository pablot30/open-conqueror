# Request #100: using the 20 € Claude and ChatGPT plans well

Part of the [weekly research report of 2026-12-19](../2026-12-19.md), by the researcher (decision 0015). Sources were read on 2026-12-19.

**Short answer.** The Claude half is answered from Anthropic's docs. The OpenAI half is not: this cloud session couldn't reach `developers.openai.com` or `help.openai.com` (DNS blocked by the environment's network allowlist), so every Codex limit below is **unverified**. To finish it, add those two hosts (and `openai.com`) to the researcher environment's allowed domains, and run this request again next week.

**1. Does Codex's automatic review count against the ChatGPT plan's Codex limits, and what are they?**
- **Unverified.** OpenAI's Codex pricing and help pages couldn't be read, so the plan name (presumably ChatGPT Plus), its limits, and whether reviews count all remain open. These are the same gaps decision 0013 left ("Still to confirm…").
- **Verified in the repo:** two of 0013's open points can now be closed. The repo is public (`gh api repos/pablot30/open-conqueror` gives `private: false`). Codex reviews again after each push: on PR #110 it reviewed commits 7cb2a74, 78f34ef and 4067bfa on 2026-12-17. **Inference:** each push to an open pull request may cost a review. That matters if reviews count against the limit.

**2. What can Codex do in the cloud on that plan?** That covers tasks started from an issue or comment, opening pull requests, scheduled work, environments and limits.
- **Unverified on every point,** for the same reason. The 2026-11-16 handover (`docs/research/2026-11-16-docs-check-and-traceability-handover.md`, line 87) already listed the same open questions: scheduled tasks, opening issues, and starting a task from an `@codex` comment. They are still open.

**3. What can Claude Code do in the cloud on the 20 € Claude plan?**
- **Plan (verified [3]):** "Pro" is $20 a month, or $17 a month billed yearly. The page shows US dollars, not euros, so the 20 € figure is the maintainer's. Usage is "1x", measured every 5 hours and every week. Max is "5x Pro" and Ultra "10x Pro". No token or session counts are published.
- **Cloud sessions (verified [1]):** available on Pro. A cloud session "counts toward your plan's usage limits alongside the rest of your Claude and Claude Code usage", and the VM costs nothing extra. Parallel tasks use "more rate limits proportionately". Auto-fix of pull requests needs the Claude GitHub App.
- **Scheduled tasks (verified [2]):** available on Pro, as a **research preview** whose "behavior, limits, and API surface may change". There are three kinds of trigger:
  - a schedule, no more often than hourly;
  - an API call;
  - a GitHub event: pull request, release or issue (opened, labeled, …).

  Runs "draw down subscription usage the same way interactive sessions do". The start limits are 100 scheduled runs an hour per account and 30 Run now or API fires an hour per task. GitHub events have per-task and per-account hourly caps, and the page doesn't give the numbers. Without usage credits, runs past the limit "are rejected until your usage window resets".
- **Matters for the repo (inference):** the supported GitHub events are pull request, release and issue, with no "review submitted" or comment event. So the review responder's "starts when a pull request review is submitted" (`docs/agents/README.md`, `docs/agents/review-responder.md`) may really be running on a pull-request event or on its daily sweep. Check the trigger at claude.ai/code/routines. The builder's "issue labelled `ready`" trigger is supported (verified [2]).
- **Measured usage so far ([#106](https://github.com/pablot30/open-conqueror/issues/106), read 2026-12-19):** four runs on 2026-12-17 to 19, each 1 to 3 minutes. Two did nothing because every `ready` issue was taken. That's too little to size the plan. The maintainer's usage-page note is due 2026-12-24.

**4. Sharing the roles of decision 0015 (inference, built on 0013)**

| Role | Proposed vendor | Why | Plan load |
|---|---|---|---|
| Orchestrator | Claude (interactive) | Needs the repo's whole context and the maintainer | Medium: the maintainer's own sessions |
| Builders | Claude (scheduled task on issue labeled) | Works today; Codex reviews them (0013) | Highest; unknown until #106 closes |
| Reviewer | Codex (automatic) | 0013; costs no Claude usage | Unknown on Plus (unverified) |
| Review responder | Claude (pull-request event + daily sweep) | Author's vendor answers its own reviews | Low: 1 to 2 minutes a run so far |
| Steward | Claude (Sundays) | Reads the repo, `gh` and docs-check scripts | Medium, once a week |
| Researcher | Claude now; Codex is a candidate | It's the heaviest and is independent of builds. Moving it would free Claude usage, if Codex can be scheduled (unverified) | Medium to high, once a week |

The table shows one imbalance. Everything except review draws on the Claude plan, while the ChatGPT plan does only reviews. If Codex can run cloud tasks from an issue (unverified), a second split would keep 0013 working: **Codex builds some issues, and a Claude scheduled task on `pull_request.opened`, filtered by author, reviews them**. The routines page gives "bespoke code review" on `pull_request.opened` as an example (verified [2]).

**Recommendation.** Don't change plans or roles yet. First, the maintainer allows `developers.openai.com`, `help.openai.com` and `openai.com` in the researcher's cloud environment, so next Saturday's run can verify the Codex half. Second, #106 runs to 2026-12-24 and adds the Codex usage page next to Claude's, including how many reviews the week used. Third, check the review responder's trigger. If both plans have headroom after that, move the researcher, or one builder a week, to Codex, with Claude as its reviewer. Only consider Max (5x Pro) if Claude's weekly limit is hit with the researcher moved.

## Sources
1. https://code.claude.com/docs/en/claude-code-on-the-web (Use Claude Code in the cloud), read 2026-12-19
2. https://code.claude.com/docs/en/routines (Automate work with scheduled tasks), read 2026-12-19
3. https://claude.com/pricing, read 2026-12-19
4. Not reachable from this session (DNS blocked), so not cited: https://developers.openai.com/codex/pricing, https://developers.openai.com/codex/integrations/github, https://help.openai.com/en/articles/11369540-using-codex-with-your-chatgpt-plan, all tried 2026-12-19
