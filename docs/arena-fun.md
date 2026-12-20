# Does a setup lead to a satisfying turn?

**Design assessment: 6/10, pending human play.** The most promising turns let a player see an opening, change the board and exploit the new position. Haste regularly changed attack reach. The Hunter’s best trick was hard to find in AI play. The most urgent pacing problem was a handful of very long fights on Broken Ground.

## What happened in the arena

A temporary event logger ran the combat AI with each faction’s balanced preset plus both level 4 characters, taking their first paths. This exceeds the preset budget and character costs differ. Use this to examine interactions, not to rank equal-price armies. Each run covered ten faction pairings, both sides, three boards and seeds 1–10. The comparison removed only the five level 4 grants in a separate data copy. Each battle had a limit of 1,000 AI calls.

| Measure | Without grants | With grants |
|---|---:|---:|
| Fights with a shove and a zone trigger on the same stack in one AI action | 151/600 | 163/600 |
| Median distinct active powers cast per fight | 6 | 7 |
| Median rounds | 10 | 10 |
| Fights longer than 12 rounds | 180 | 174 |
| Reached the action limit | 15 | 13 |

Each faction appeared in 240 battles per run. These figures count fights, so repeated triggers in one fight count once.

| Power | Cast | Observed payoff |
|---|---:|---|
| Tailwind | 234 | 129 with a longer walk followed by an attack |
| Quick March | 215 | 100 with a longer walk followed by an attack |
| Scree Fall | 172 | 32 with an entry trigger, including 7 with Hurl on the same stack in that action |
| Barb Snare | 105 | 23 with a trigger, including 5 with an immediate Barbed Tongue pull into the new snare |
| Deep Mire | 14 | 11 with a trigger |

A longer walk exceeded the acting stack’s movement allowance with haste removed. The count excludes bonus steps. It cannot establish that the stack had no shorter path. Zone triggers miss the value of forcing a detour. The AI’s choices measure what it discovers, and human players may find different tactics.

## Three turns to investigate

1. **Open Field, Veined vs Giantkin, seed 10, round 5.** The Hunter laid a snare and pulled a Frost Giant into both Blight and the snare. Test whether a player can predict the landing hex and both effects before committing.
2. **Open Field, Cruths vs Tomb Courts, seed 1, round 4.** A Wind Djinn slid Woad Runners into Caltrops and Fire Pots. Swap sides and ask whether the Cruth player saw the danger early enough to change course.
3. **Broken Ground, Tomb Courts vs Giantkin, seed 1.** The fight reached round 139. Ten of the 40 games for this pairing on this board hit the cap. Investigate routes, obstruction and AI decisions during the last stretch before tuning damage. Timeouts also occurred without the new powers.

## Next playtest

Start with Open Field. Try the same position with both sides, then repeat on Broken Ground. Give no combo hints in the first game. Ask each player which turn they would replay, when they felt out of options, and which move they would try next. Record whether they could point out a trap’s full footprint, the projected landing hex and a way to avoid it. Repeat with a preview of the affected hexes and compare discovery of the combo. Keep the roster fixed for that comparison.
