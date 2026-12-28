# Elite troop trials, run 1 · 28 December 2026

**Resume with the Stone Guard's Stonewall decision.** On Open Field, Giantkin against Cruths, seed 122800, turn 41, the AI gives up a 21-damage attack to raise pillars. The attack wins all three replay pairs. Across 160 sampled Stonewall decisions the AI gained 28 pairs and lost 39. Before changing the rule, measure how often a pillar prevents an enemy attack, blocks a friendly shot or costs the guard a useful attack.

The [simulation report](../../reports/elite-trials/README.md), [offline viewer](../../reports/elite-trials/replay.html) and [trial rosters](../../data/trials/elite_troops.json) are saved in `fdc87d45ac1f69f2234f433b6d4f2da63b6e13d0` on `master`. The playable rosters are unchanged.

## Design state

- **Cruths** now have a high-tier ranged concept with lingering fire on every third arrow. Only arrows fired advance the count. The trial uses three connected hexes and 5 damage on entry or turn start through the next round. Tier, damage and duration remain open. Keep tier 5 for the next test. In 864 games each, this lineup won 419, the identical plain archer won 394 and the original Riders and Teulu won 446.
- **Symmachy, Shariw, Djinn Courts and Giantkin** each have a separate trial lineup. The report records the charge, mark, poison, flight, lightning, pillar and sweep rules. The Veined and Reedfolk served as comparisons. Their reviews and the standalone undead lineup remain open.
- **AI follow-up** should inspect rare uses of Cut Channel and Shatterstone. For fire, compare actual victims with the intended targets. Only 58 of 97 sampled shots aimed at clusters burned multiple stacks. Seed 122820 on Open Field and seed 122809 on Narrow Ford show opposite results.

## Evidence to preserve

The final run includes the Narrow Ford fix that keeps the fire connected around trees. It covered 6,480 battles and 11,309 decisions. Three paired continuations per decision changed the winner in the same direction 300 times across 281 battles. Of these decisions, 252 favoured the AI and 48 favoured the simple move. Each pair compares an entire move, so a change can depend on position and target as well as the power.

All 359,082 checks passed on the isolated revision. The ten focused suites passed 129 checks in both builds. Full tracing reproduced all 12,557 turns in the 281 battles. The shared workspace also had a pre-existing Brood Hunter ally-pull failure at `tests/test_skirmish.cpp:651` with one use in 40 battles against a minimum of two. It reproduced on the pre-trial sources. Preserve unrelated local edits and use a clean checkout of the recorded revision for comparisons.

For a full replay of the Stonewall example, build the native simulator as described in the report, then run this from the repository root and open the resulting JSON in the viewer.

```sh
python3 scripts/elite_trials.py --replay field giantkin cruths --seed 122800 --out /tmp/elite-results
```
