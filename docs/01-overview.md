# 01. Overview

## Problem

People who use several subscription-based AI CLIs (Claude Pro/Max, ChatGPT Plus/Pro for Codex, Gemini…) face three problems:

1. **They don't know how much quota is left.** Each CLI has its own way to check (`/usage`, `/status`…), and each has to be opened separately.
2. **They don't know when it resets.** The 5-hour limit window of Claude/Codex starts counting **from the first message**, so the reset time drifts with when work starts.
3. **The reset lands at an inconvenient time.** Example: start at 9:00, run out of quota at 11:00, no reset until 14:00, losing 3 hours in the middle of the workday.

## Solution

A small widget always visible on the desktop:

- **Meter**: a used-% bar for each provider and each window (5h / weekly / daily), a countdown to the reset, and a dot showing which CLI is running.
- **Scheduler**: automatically sends `hi` (cheapest model) at a computed time to open the window early and place the reset where it helps. Example: prime at 6:00, the window runs 6:00–11:00; start work at 9:00, use up the quota by 11:00 and get a reset right away, with a new window 11:00–16:00.

## Goals

| Goal | Target |
|------|--------|
| Small | Windows exe < 2 MB, idle RAM < 20 MB, idle CPU ~0% |
| Accurate | Prefer official figures from the provider; estimated figures must be clearly labeled "estimated" |
| Private | No telemetry, no intermediary server, tokens never leave the machine |
| Reliable | The prime schedule still runs when the app is closed (via the operating-system scheduler) |

## Non-goals (at least for v1)

- No API cost calculation (ccusage and other tools already do this). Could be added later.
- No proxying or intercepting of CLI requests.
- No circumventing limits. The scheduler only chooses the **start time** of a window via a legitimate request from the user themself; it does not increase the total quota.

## Target users

Developers who use 1–3 AI CLIs daily on a subscription, mainly on Windows and macOS.

## Product name

Code name: **AIUsageMeter** (namespace `aum`). Product name candidates:

| Name | Meaning | Remarks |
|------|---------|---------|
| **TokenTide** ⭐ | The tide of tokens: rises and falls in cycles, with a "tide table" that forecasts ahead | Fits both features (meter + reset schedule), memorable, easy to make a logo for |
| QuotaPulse | The pulse of the quota | Short, suggests real-time |
| ResetClock | Reset clock | Very clear but a bit dry |
| LimitLens | A lens on the limits | Emphasizes the meter, doesn't convey the scheduler |
| Cadence | A steady rhythm | Emphasizes scheduling, somewhat generic |

Proposal: **TokenTide**. Before deciding, check for name collisions on GitHub, Microsoft Store, App Store, Google Play and domain names.
