# Local agent handoff for the 80-battle playtest

**Pending on the local Godot machine.** Smoke-test the playtest series from
`master` before the first human session. The native tests ran in the remote
workspace. Godot was unavailable there. This is a one-time check for the
series introduced in `8f772e9`.

From the repository root, use Godot 4.7 or newer. Set `GODOT_BIN` if needed.
The launcher stages the data, builds UmmCombat and imports the project.

```bash
git rev-parse --short HEAD
./scripts/run_godot.sh --headless --script res://tests/playtest_series.gd
./scripts/run_godot.sh --headless --script res://tests/skirmish_smoke.gd
```

Check both exit codes and the console for script, import and native errors.
The series test uses a separate temporary notebook. For the visual check,
use a disposable profile so test results stay out of the player's reviews.
On Linux, use the same temporary data directory for both launches.

```bash
smoke_data="$(mktemp -d)"
XDG_DATA_HOME="$smoke_data" ./scripts/run_godot.sh -- --battle-alpha
# After saving the first two reviews and closing the game, check persistence.
XDG_DATA_HOME="$smoke_data" ./scripts/run_godot.sh -- --battle-alpha
```

1. Choose **Playtest series** against the AI. Expect 80 entries. Deploy
   battle 01 on Broken Ground, Giantkin vs the Veined, 5,525 gold each,
   seed 75001. Finish the battle. Auto-battle is fine for this check.
2. Open **Review battle**. Check losses, damage, powers and the winner.
   Enter a rating and a two-line note containing Æ Ø Å. Choose **Save &
   trade armies**. Battle 41 should have the same seed, map and rosters
   with the factions reversed. Concede, review and choose **Save & next**.
   Expect 2/80 reviewed and battle 02 selected.
3. Restart. Check **Review history** for both attempts and the original note.
   Replay 01, review it and export. Verify that `reviews.json` contains three
   attempts and progress is still 2/80. Check that the schedule, review
   controls and export message fit at 1280 × 800.
4. Switch to hotseat. Verify independent progress, both deployment handoffs
   and the winner after a concession. Return to setup and check that normal
   skirmishes still open.

Report the commit, Godot version, platform and pass/fail for each check.
For a failure include the first error, fixture number and reproduction steps.
Keep the player's existing reviews intact. See [the playtest guide](docs/arena.md#playtest-series).
