# Combat alpha playtest

[Battle preview](battle.png) · [Scripted animation sample, 6.9 seconds](battle.avi) · [Win rates by budget and opening](alpha-compositions.csv) · [Simulation records](alpha-compositions.zip)

## Reading the battlefield

The painted valley uses the original hex coordinates and movement rules. Coloured bases and count plates show ownership. A gold border identifies the active stack. All five factions share the same ground for this round of testing. The board and turn order use the same illustrations. Campaign maps and towns retain their existing art.

Look for the release, flight, impact and damage number. Slung stones arc higher than arrows. Spell projectiles can scatter from the reticle. The cloud perimeter indicates which hexes deal damage at turn start, including friendly stacks. The video uses staged events in the Godot board renderer. It shows the effects in isolation. Figures use one painted pose each, with motion and effects driven by combat events.

## Equal-budget computer purchases

Across 12,000 battles per version the spread between the strongest and weakest faction fell from 29.6 to 8.8 percentage points. At 5,000 gold alone it fell from 45.5 to 9.7 points. The opening columns below pool all budgets after tuning.

| Faction | Before | After | Standard | Rush | Stonewall | Skirmish | Powers first |
|---|---:|---:|---:|---:|---:|---:|---:|
| Cruths | 52.5 | 51.5 | 58.6 | 48.8 | 45.5 | 47.5 | 57.0 |
| Tomb Courts | 68.0 | 45.1 | 45.6 | 41.2 | 46.1 | 46.0 | 46.7 |
| Giantkin | 47.4 | 47.0 | 47.6 | 43.2 | 49.1 | 46.9 | 48.3 |
| Reedfolk | 38.4 | 52.5 | 55.6 | 46.9 | 59.4 | 48.2 | 52.2 |
| Veined | 43.8 | 53.9 | 56.5 | 52.8 | 52.7 | 51.7 | 55.8 |

Each faction drew 200 purchasing seeds at each of 3,500, 5,000 and 8,000 gold. We paired all ten opposing faction combinations, reversed deployments and rotated three layouts. Every pair of openings occurred eight times per budget per matchup before swapping sides. The experimental opening preferences fade by round seven. The shipped AI scores moves normally. Old and new tests use matching seeds but both the rosters and the rules changed. Repeated armies and mirrored games are correlated.

## Which combinations stood out?

We screened 1,100 distinct roster configurations per faction at 5,000 gold and another 1,000 at 8,000, including split stacks, different hero counts and branches. The 42,000 exploratory battles used the previous rules. These examples compare troop-only appearances with both units against other troop-only appearances of the same faction. They show associations with whole army builds. They do not measure a pair's isolated effect.

| Pair | Gold | Appearances together | Both | Other armies |
|---|---:|---:|---:|---:|
| Reed Hunter and Reed Poler | 5,000 | 1,058 | 75.8% | 54.5% |
| Dune Stalker and Shariw Scout | 8,000 | 194 | 87.6% | 63.9% |
| Cruth Slinger and Woad Runner | 5,000 | 1,136 | 79.1% | 65.8% |
| Vein Grub and Vein Spitter | 5,000 | 1,008 | 75.3% | 59.2% |
| Giant Mauler and Hill Giant | 8,000 | 1,080 | 50.5% | 43.4% |

We separated skirmish prices from campaign recruitment and varied purchases, troop splits and character paths. In a separate 5,000-gold stress test, filling the army with a basic frontline unit won 93–100% against the previous buyer and 10–34% against the new one. Pure Cruth Slingers still won 66.2%. Watch for overcorrection against cheap melee troops.

## Specialist progression

A mark or root enables a specialist follow-up. Poison and slow enable ranged follow-ups. Daze and weakness enable melee follow-ups. The rank of the attacker finishing the combo sets the bonus. Tier or level three gives 15%, four gives 21%, five gives 27%, and each additional level adds six points up to 55%. Only the best qualifying bonus applies. Ride Down keeps its 25% minimum against controlled targets. The AI accounts for allies that can exploit a setup before the enemy acts. In 3,009 of 12,000 new purchase battles, at least one attack received a bonus, including Ride Down.

Character prices rise by 10% of the base hire fee per level in skirmishes, previously 50%. The ten active classes gain two damage and 9–12 HP per level. Their growth and the combat rules also apply in the campaign.

At 5,000 gold we tested one hero plus a fixed mix of lower-tier support against purchased opponents. Each row represents 1,600 battles per available version. We alternated classes and branch choices. The opponent builder changed too, so compare the progression within each column.

| Hero level | Before | After |
|---|---:|---:|
| 1 | 88.4% | 13.8% |
| 2 | 76.1% | 15.9% |
| 4 | 44.5% | 20.2% |
| 6 | — | 34.1% |
| 8 | — | 51.9% |
| 10 | — | 66.9% |

Higher ranks were too expensive to test consistently across the old rosters. A separate test allocating roughly 3,000 gold to one troop tier returned 34.2%, 46.9%, 46.7%, 56.1% and 58.5% from tier one to five. Tiers two and three were effectively tied. Early hero builds are still weak in this test.

## Fixed lineups

The original refit to the new prices made the Giantkin combo win 95.8% of its games. We compared alternative rosters at the same budget, then ran 6,500 games with separate evaluation seeds. Cruths and Tomb Courts combo presets now each field a level-eight specialist. The full crew adds two level-four characters to each balanced roster and ignores the competitive budget, as it does in the game.

| Faction | Balanced | Focused | Combo | Full crew |
|---|---:|---:|---:|---:|
| Cruths | 38.8 | 46.0 | 49.8 | 57.2 |
| Tomb Courts | 36.3 | 43.7 | 57.3 | 45.5 |
| Giantkin | 70.2 | 56.0 | 53.8 | 68.4 |
| Reedfolk | 67.5 | 49.2 | 39.5 | 42.4 |
| Veined | 37.2 | 55.2 | 49.5 | 36.5 |

These figures compare the same preset type across factions. Each faction played 600 games per preset, or 800 for full crews including Open Flanks. The fixed balanced and full crew modes still favour Giantkin. Increasing all Giantkin prices again risks weakening a faction already below 50% in computer purchases.

## Human alpha plan

1. Play the same seeded battle twice, swapping sides. Try a rush and a defensive opening. Record the layout, armies, initiative winner, finishing round and result.
2. Start with Giantkin versus Veined full crews and Reedfolk versus Tomb Courts balanced armies. Compare the same factions with 5,000-gold purchases. Check for dominant stacks and low-level heroes that feel like wasted gold.
3. Set up Grave Bind, then attack with a specialist. Check the preview and combat log. Repeat with poison and a ranged attacker. Move an ally and an enemy into the lich cloud and verify both take damage on their respective turns.
4. At 1366×768 and 1920×1080, watch a crowded fight at normal speed. Record any unclear active turn, hidden target, ambiguous projectile, clipped count or missed hazard tick. Include the seed, round and screenshot.
5. Before beta, retest reproducible blockers, revise the strongest fixed rosters and check campaign hero growth against actual play. Human alpha and beta are pending.

## Record format

The archive contains 128,500 battle rows. W and L are from faction A's perspective even when deployments swap. Early harness builds printed the loop counter as the seed. Those records use the combat seeds reconstructed from the job schedule. The opening columns name both policies. The driver and scoring fragment document how action preferences were applied.

- In explore and more files, the three suite numbers give roster A index, roster B index and trial index in the corresponding exploration JSON.
- In before and release purchases, suite gives budget and trial index i. Roster A uses i. B uses (31i + 17j + 1) modulo 200. Here j is the zero-based faction pair index in combinations of Cruths, Tomb Courts, Giantkin, Reedfolk and Veined, in that order.
- In levels, the suite gives troop tier or hero level and trial index. The opposing purchases start at seed 14000. In checks, numeric labels are percentages of the budget earmarked for the shooter. The opposing purchases start at seed 6000. The stress tests predate the final fixed lineup changes.
- In selected files the filename gives the lineup. The crew suite uses a 5000 label for the underlying troop roster. The two characters are extra. The initial file records the earlier refit.
