# Symmachy · Unit weights

Open [the overview](index.html) locally. Switch between the three lineups, then choose an opponent, field or starting side. Select a stack to see how often its presence changed the winner in each direction.

## Tier 5 · Double damage on a pinned Charge

The latest trial keeps Ice Arrow on the Desert Archer. A pinned target has enemies on opposite sides. When the Rider Knight charges into a pin, it earns the full 50% run-up bonus alongside the usual 50% pin bonus. The target cannot retaliate. The Knight must ride at least one hex to use Charge. The cooldown remains three turns.

| Attack with a base hit of 20 | One hex | Two hexes | Five hexes |
|---|---:|---:|---:|
| Ordinary pinned hit | 30 | 30 | 30 |
| Unpinned Charge | 22 | 24 | 30 |
| Pinned Charge under the previous rule | 32 | 34 | 40 |
| Pinned Charge under the new rule | 40 | 40 | 40 |

This rewards setting up a short charge with a second stack. A five-hex charge into a pin already dealt double damage. The [paired battles](pin.csv) compare the two rules while the [stack data](pin-weights.csv) repeat all five omissions with the new rule.

| Charge rule with Ice Arrow | Pinned charges | Giantkin / 1,440 | Reedfolk / 1,440 | Total wins / 8,640 |
|---|---:|---:|---:|---:|
| Distance bonus on every charge | 906 / 8,196 | 157 | 124 | 2,193 (25.38%) |
| Double damage when pinned | 1,004 / 8,224 | 161 | 128 | 2,211 (25.59%) |

The pin rule turned 60 losses into wins and 42 wins into losses. The remaining 8,538 winners were unchanged. The gain of 0.21 percentage points is small. An approximate 95% interval based on 240 paired seed averages spans −0.02 to +0.43 points. The reason to keep testing this rule is the extra incentive to set up a pin.

| Latest lineup | Gold share | Opening AI threat | Damage dealt | Damage taken | Wins without stack |
|---|---:|---:|---:|---:|---:|
| 9 Levy Spearmen | 17.1% | 14.9% | 10.9% | 16.7% | 377 |
| 6 Desert Archers | 20.4% | 22.6% | 13.4% | 14.1% | 156 |
| 6 Armoured Warriors | 27.6% | 26.0% | 42.4% | 34.5% | 4 |
| 3 Rider Archers | 22.5% | 22.0% | 20.0% | 20.7% | 99 |
| 1 Rider Knight | 12.4% | 14.5% | 13.3% | 14.1% | 221 |

## Tier 2 · Moving the ice burst to the Desert Archer

**Try Ice Arrow in the next playtest.** With nine spearmen, the T2 Desert Archer carrying ice won 260 more battles than the T5 Rider Knight carrying ice. The Knight kept 9–15 damage, physical Charge and the same three-turn cooldown. The Rider Archer kept Mounted Archery. All changes remain in the simulator.

| Who carries ice | Total wins / 8,640 | Giantkin / 1,440 | Reedfolk / 1,440 |
|---|---:|---:|---:|
| Neither, physical Charge only | 1,965 (22.74%) | 99 (6.88%) | 84 (5.83%) |
| T5 Rider Knight | 1,933 (22.37%) | 100 (6.94%) | 84 (5.83%) |
| T2 Desert Archer | 2,193 (25.38%) | 157 (10.90%) | 124 (8.61%) |

Ice Arrow is optional. It spends one arrow, uses the usual shot against the primary target and sits out the archer’s next three turns. The burst still happens if the primary dies. Each adjacent stack, including allies, takes half normal damage against its own defence. Range and cover apply to the arrow. The burst originates at the impact hex. Every surviving victim independently rolls a 25% chance of Slow before resistance and Ice Ward. Slow caps movement at two hexes on the victim’s next turn.

The archers could hit clusters earlier. They caught at least one extra enemy on 4,790 of 8,450 shots (56.7%) and hit an ally on 162 (1.9%). The Knight’s burst caught an extra enemy on 13.4% of charges and an ally on 4.1%. Either burst can do both. Ice Arrow slowed enemies 3,514 times and allies 36 times.

Moving the burst turned 1,086 losses into wins and 826 wins into losses. The net gain was 3.01 percentage points. An approximate 95% interval based on 240 paired seed averages across 36 matchups spans +1.99 to +4.03 points. Both difficult matchups still favour the opponent.

The [paired battles](arrow.csv) compare the three lineups. The [Ice Arrow weights](arrow-weights.csv) show Desert Archers dealt 13.4% of the army’s damage, up from 11.6%. Armoured Warriors still dealt 42.4%. Without them the Ice Arrow army won just four battles.

## Ice Charge reference lineup

The [Ice Charge trial army](../ice-charge/README.md) won 1,933 of 8,640 battles. In the [stack data](weights.csv), removing all six Armoured Warriors left the army with zero wins. Every other omission also left fewer than 4% wins. The smaller armies receive no replacement for their missing gold, so the results measure how much this lineup depends on each stack. They cannot establish a fair price.

| Stack | Gold share | Opening AI threat | Damage dealt | Damage taken | Wins without stack |
|---|---:|---:|---:|---:|---:|
| 9 Levy Spearmen | 17.1% | 14.9% | 11.1% | 16.6% | 305 |
| 6 Desert Archers | 20.4% | 22.6% | 11.6% | 14.0% | 142 |
| 6 Armoured Warriors | 27.6% | 26.0% | 43.0% | 34.9% | 0 |
| 3 Rider Archers | 22.5% | 22.0% | 20.6% | 20.6% | 89 |
| 1 Rider Knight | 12.4% | 14.5% | 13.7% | 14.0% | 182 |

The AI averages expected damage against living enemy stacks, multiplying by 1.25 for a shooter with ammunition. The overview averages each stack’s share of that score at deployment. The AI reassesses threats during play and also evaluates position and abilities. Damage shares use total actual HP lost in full battles. Damage taken includes hazards and friendly hits. Damage dealt counts only HP credited to an attacker.

## Tier 1 · Levy Spearman

Nine spearmen cost 855 gold. Against Giantkin they dealt 8.0% of the army’s damage and absorbed 16.2%. Against Reedfolk they dealt 10.7% and absorbed 16.1%. The following trials keep the other four stacks and all abilities fixed.

| Levy | Stack HP | Army gold | Giantkin / 1,440 | Reedfolk / 1,440 | All wins / 8,640 |
|---|---:|---:|---:|---:|---:|
| 9 at 95 gold, 8 HP, 5 defence | 72 | 5,000 | 100 | 84 | 1,933 (22.37%) |
| 9 at 95 gold, 8 HP, 7 defence | 72 | 5,000 | 114 | 105 | 2,039 (23.60%) |
| 9 at 95 gold, 10 HP, 5 defence | 90 | 5,000 | 123 | 133 | 2,364 (27.36%) |
| 11 at 77 gold, 8 HP, 5 defence | 88 | 4,992 | 150 | 160 | 2,609 (30.20%) |

The larger levy produced the most wins in the [levy comparisons](levy.csv). Its base damage per stack strike rises from 9–27 to 11–33. A lower price alone does nothing if the army still fields nine. These trials used Ice Charge throughout. Their gains cannot be added to the Ice Arrow results.

## Reproduce the comparison

From the repository root, run

```sh
cmake --build godot/native/build --target battle_sim --parallel 5
python3 -B scripts/unit_weights.py --reference reports/elite-trials/ice-charge/games.csv
python3 -B scripts/ice_arrow_trials.py
python3 -B scripts/ice_arrow_trials.py --pin-charge
```

The reference check matched every full-army winner from seeds 122800–123039 across six opponents, three fields and both starts. Five replays per battle leave each starting hex vacant in turn, preserving the other stacks’ positions, initiative rolls and tie breaks. Decisions and subsequent rolls can diverge. The difference in win rates is in percentage points. Several stacks can be essential to the same win, so these differences overlap.

For a different army, run `scripts/unit_weights.py` without the reference check and use `--out` for a separate report. Use `--skip-levy` to run only the stack comparisons. Use `--faction giantkin` or another elite army ID to measure a different lineup. Keep the generated JavaScript files beside the HTML.
