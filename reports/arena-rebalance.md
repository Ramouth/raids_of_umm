# Tomb Courts pricing and faction tactics

**Tomb Courts fell from 79.4% to 48.9% across equal-budget armies.** The faction still rewards holding ground and controlling movement. Its combo army won 63.2% when it opened with stonewall and 15.3% when it rushed. The spells, gas, poison and roots retain their effects.

[All strategy matchups](arena-rebalance.csv) · [Battle records, rosters and replay scripts](arena-rebalance.zip)

## Results for 5,000 gold

The first two columns average all five openings. The remaining columns show win percentages after the changes, with 1,800 games per cell. Each opening faced every opposing opening equally often.

| Faction | Before | After | Standard | Rush | Stonewall | Skirmish | Powers first |
|---|---:|---:|---:|---:|---:|---:|---:|
| Tomb Courts | 79.4 | 48.9 | 50.7 | 29.6 | 57.6 | 57.2 | 49.4 |
| Giantkin | 58.3 | 57.7 | 60.5 | 57.8 | 54.9 | 55.9 | 59.4 |
| Cruths | 37.0 | 49.0 | 57.0 | 46.9 | 41.8 | 42.3 | 56.8 |
| Veined | 43.1 | 48.9 | 51.0 | 41.1 | 50.0 | 51.7 | 50.7 |
| Reedfolk | 32.2 | 45.6 | 40.4 | 35.2 | 63.7 | 48.8 | 39.7 |

**Rush works best with focused Giantkin.** They won 62.5% with rush and 53.2% with stonewall. The same charge is a poor fit for balanced Giantkin at 38.8%. Reedfolk had the clearest preference for stonewall across all three builds. For the Cruths, standard and powers first were effectively tied.

**The strongest remaining priced army is Giantkin combo.** It won 74.5%, down from 80.7% before the changes. Balanced Giantkin won 41.8%. A broad faction penalty would also weaken that lineup. Test counters to the double Frost Giant formation next.

As a separate check, the standard arena simulator played 3,600 games over 20 seeds with ordinary AI on both sides. Tomb Courts won 593 of 1,440 appearances (41.2%), down from 1,113 (77.3%). Opening choices and seed selection both affect the headline number.

## Full crews

These preset fights add two level-four characters to each balanced army without charging for them. Character prices have no direct effect here. Changes to the underlying troop roster and unit stats do carry through.

| Faction | Before | After | Standard | Rush | Stonewall | Skirmish | Powers first |
|---|---:|---:|---:|---:|---:|---:|---:|
| Tomb Courts | 82.4 | 59.7 | 60.7 | 56.3 | 62.8 | 61.8 | 56.7 |
| Giantkin | 43.9 | 47.3 | 46.2 | 49.3 | 50.2 | 49.0 | 41.8 |
| Cruths | 63.3 | 68.7 | 60.0 | 56.7 | 87.3 | 78.3 | 61.2 |
| Veined | 49.6 | 54.6 | 53.5 | 42.5 | 66.8 | 55.2 | 55.0 |
| Reedfolk | 10.9 | 19.7 | 14.5 | 7.0 | 39.5 | 22.2 | 15.5 |

The largest remaining gap is between Cruths and Reedfolk in full crews. Check the character pairings and their interactions with troop placement before raising Reedfolk stats again.

## Armies bought by the computer

The computer assembled ten armies per faction with 5,000 gold each. For this extra sample, both sides used the same opening, played on each of the three boards and swapped deployments. This gave 3,000 games per version, with 1,200 appearances per faction. The purchase seeds ran from 1 to 10 and combat used seed 1 throughout. All games finished.

| Faction | Before | After |
|---|---:|---:|
| Tomb Courts | 96.8% | 61.1% |
| Giantkin | 42.2% | 44.2% |
| Cruths | 57.8% | 75.8% |
| Veined | 29.7% | 34.2% |
| Reedfolk | 23.6% | 34.7% |

Tomb Courts won 85.1% in an intermediate pass with Auletes at 350 gold. The builder bought both characters for 750 gold in all ten armies. Raising Auletes to 1,000 puts the pair at 1,400 gold and leaves less for troops. This was the largest price change. It only affects purchased armies and campaign hiring. None of the three priced presets field Auletes, and the full crew receives him for free.

Cruths now lead this smaller sample. Testing a wider variety of army purchases and combat seeds would help separate roster strength from the builder’s purchasing choices.

## What changed

| Unit or character | Gold before | Gold after |
|---|---:|---:|
| Desert Archer | 120 | 150 |
| Scorpion Rider | 160 | 225 |
| Wind Djinn | 700 | 850 |
| Hypaspist | 200 | 400 |
| Auletes | 150 | 1,000 |
| Tarian | 1,150 | 950 |
| Hill Giant | 400 | 375 |
| Stone Slinger | 600 | 625 |
| Mauler | 800 | 775 |
| Stone Guard | 1,000 | 950 |
| Frost Giant | 1,400 | 1,525 |

Character prices are base hire costs. The existing level multiplier still applies in skirmishes. These prices come from shared game data, so recruitment outside the arena is affected too.

- Reedfolk Polers gained one hit point and Marsh Hunters gained one attack.
- Frost Giant defence dropped from 15 to 14. Stone Slinger maximum damage dropped from 11 to 10.
- All three Tomb Courts presets now buy fewer troops. The Cruths combo trades two slingers for two Painted Blades with the savings on Tarian. Giantkin combo replaces one Stone Slinger with a Hill Giant. Every priced preset spends exactly 5,000 gold.

## Method

The comparison pairs 30,000 games before and 30,000 after. Each version covers ten faction pairs, 25 opening combinations, three boards, seeds 1–5, both deployments and four rosters. The boards are Field, Narrow Ford and Broken Ground. The 22,500 priced games per version match balanced against balanced, focused against focused and combo against combo. Full crews add 7,500 games per version.

The experimental openings influence the AI's choices for the first six rounds. Rush favours closing distance and reaching shooters. Stonewall holds the line near friendly shooters. Skirmish favours safe firing positions and withdrawal. Powers first gives additional weight to abilities. Standard uses the game AI unchanged. The preferences fade by round seven and remain confined to the simulator.

The same seeds recur across matchups. Small differences deserve a larger seed sample. This measures the combined price, preset and stat changes across the selected armies. Human purchases and campaign economics were outside the simulation. All 60,000 paired strategy games finished within 1,000 AI calls each.
