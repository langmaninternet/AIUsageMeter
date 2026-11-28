# 04. Scheduler: aligning resets with a plan

## Idea

For Claude Code and Codex, the 5-hour window **starts at the first request** after the previous window expires. Sending a minimal request (`hi`) at a chosen time pins the window's start time, and therefore pins the reset time.

Example, working 9:00–18:00, window L = 5h:

| | Windows | Windows touching work hours |
|---|---|---|
| No prime | 9:00–14:00, 14:00–19:00 | 2 |
| Prime at 6:00 | 6:00–11:00, 11:00–16:00, 16:00–21:00 | **3** |

The total quota does not increase. The user simply gets to use the first window's quota earlier and receives resets while working instead of after hours.

## Input

```jsonc
{
  "schedule": {
    "timezone": "Asia/Ho_Chi_Minh",
    "workdays": {
      "mon-fri": { "start": "09:00", "end": "18:00" },
      "sat": null                          // null = no prime
    },
    "providers": {
      "claude": {
        "enabled": true,
        "mode": "auto",                    // auto | manual
        "firstResetAfter": "02:00",        // auto: how long after work starts the first reset happens
        "manualResets": ["11:00", "16:00"],// manual: desired reset times
        "chain": true,                     // prime again right at each reset during work hours
        "model": "haiku",
        "prompt": "hi"
      }
    }
  }
}
```

## Planning algorithm

For each workday, for each provider with `capabilities().canPrime`:

```
L        = window length (5h, read from the provider)
W0, W1   = work start and end times
T1       = (auto) W0 + firstResetAfter   |  (manual) manualResets[0]
Resets   = [T1, T1+L, T1+2L, …] while < W1   (manual: exactly the list the user entered)

Start-of-day prime: P0 = T1 − L                  → opens a window ending at T1
Chain prime:        Pk = Resets[k-1] + 1 minute  → opens a new window right at the reset,
                                                    even while the user is on lunch break
```

Constraints and handling:

1. **P0 falls while an old window is still active** (e.g. working late the night before): the `hi` request would only count toward the old window and not open a new one. Before P0, if the snapshot shows `resetsAt > P0`, move the prime to `resetsAt + 1 minute` and warn "off plan by X minutes".
2. **Chain right after the user has been working:** if a new window already exists at Pk (because the user typed something), skip that prime. Priming then would be harmless but unnecessary.
3. **Weekly quota nearly exhausted** (> 95%): do not prime, only notify.
4. **Providers with fixed resets** (Gemini, Copilot): no scheduling; the UI hides the prime option.

## Calibration

The actual window start time may be rounded (e.g. down to the hour). ⚠️ Needs verification for each provider. After every prime:

1. Re-read `resetsAt` (Claude: usage endpoint; Codex: new `token_count` event).
2. Record `observedStart = resetsAt − L` and the offset `observedStart − primeTime`.
3. After ≥ 3 samples, infer the rounding rule (`none` / `floorHour` / …) and save it in `state.json`. From then on the planner computes P0 using this rule. Example with `floorHour`: to get a 6:00–11:00 window, priming at 6:05 still gives the right result and avoids the risk of a 5:59 prime falling into 5:00.

## Execution

The schedule is **synced to the operating-system scheduler** so it still runs when the app is closed:

| Platform | Mechanism | Notes |
|----------|-----------|-------|
| Windows | Task Scheduler via COM `ITaskService`, folder `\AIUsageMeter\` | `WakeToRun` + `StartWhenAvailable`; runs as the current user, no admin needed |
| macOS | LaunchAgent `~/Library/LaunchAgents/…plist` with `StartCalendarInterval` | launchd does not wake the machine; waking requires `pmset` (root). State this limitation clearly in the UI |

Each task runs `aum.exe --prime <provider> --plan-id <id>`. Headless mode:

1. Re-check the conditions (constraints 1–3 above) at run time.
2. If later than `maxLateness` (default 120 minutes) relative to the planned time, e.g. because the machine was off, skip and log it.
3. Run the prime command via `ICommandRunner`, 60s timeout, retry 3 times (after 1, 2, 4 minutes) on network errors.
4. Calibrate, write the result to `prime-log.jsonl`, send a notification on failure.

`PrimeScheduler` uses a **reconcile** strategy: each time the plan is recomputed, it is compared with the existing tasks in the `\AIUsageMeter\` folder, and tasks are added, updated and deleted to match. Tasks outside this folder are never deleted.

## Risks

- **The machine sleeps or wake timers are disabled** (common on laptops on battery): the prime is missed. Mitigation: `StartWhenAvailable`, and a UI warning when disabled wake timers are detected.
- **Terms of service:** a prime is a legitimate request sent with the user's own account, at a very low frequency (a few times per day). Never run primes in a tight loop. The planner caps primes at 6 per day per provider.
- **CLI format changes:** the prime command is configurable (template), so the user can edit it without waiting for an update.
