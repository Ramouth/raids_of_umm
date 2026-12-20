# Combat System and Faction Playtest Proposal

**Status: proposal for testing.** This report uses the current four-land campaign
direction in `Factions.md`, and the combat tools already present in the engine.
It does not lock new faction lore or final unit numbers.

## The question

Combat already has meaningful positioning: armies deploy on a hex grid, terrain
and obstacles shape routes, and abilities can create zones, change statuses, or
push, pull, slide, and reposition stacks. The next design step is to make those
tools read clearly through faction rosters and produce satisfying combinations.

The proposal is to give each faction a distinct battlefield job, then let a few
units or character abilities create area damage or displacement. A setup should
help a follow-up attack, but should not be required for a useful turn. Players
should be able to spot the setup, understand its answer, and choose whether to
commit their own formation to it.

## Hypothesis

**If factions have different movement and formation strengths, and each roster
has a small number of legible area or displacement tools, then players will make
more varied tactical choices and enjoy combo turns without one combo dominating
the battle.**

This hypothesis is supported if playtests show all of the following:

- Players can describe what each faction wants to do after a short introduction.
- Area attacks and forced movement are used regularly, but ordinary attacks and
  defense remain useful choices.
- Players can name a setup and a counter to it (for example: pull enemies into a
  bramble zone; spread out, clear the zone, or push the caster away).
- Faction win rates remain close in equal-budget, side-swapped tests, and no one
  unit or ability decides most battles on its own.
- Players report memorable choices and close escapes, rather than turns where a
  combo removes their ability to respond.

## Proposed faction jobs

These are combat identities for testing, built from the four lands in
`Factions.md`. The desert peoples may remain allied or become separate rosters;
that story decision is still open.

| Land / faction | People | Battlefield job | Strength | Main answer |
|---|---|---|---|---|
| **Lush — Cruths** | Human warbands and British noble households | Fast pressure and isolated strikes | Reach a weak point, hit hard, then reposition; reward a unit for fighting away from its own line | Protect vulnerable shooters, screen approaches, and punish exposed attackers |
| **Ice — northern people** | Human settlers and shielded fighters | Hold ground and deny movement | High staying power, defensive formations, and controlled pushes that protect a line | Flank, separate the formation, or refuse a costly frontal attack |
| **Desert — Ushari's people and tomb watchers** | Human skirmishers, oath-bound infantry, djinn and desert beasts | Control lanes and punish predictable movement | Pin a route with hazards, flank a held target, and use selective ranged pressure | Take another route, clear or wait out a hazard, and avoid giving the phalanx a clean front |
| **Below — the Veined** | Inhuman, dead-consuming creatures | Attrition and corpse-driven pressure | Wear down clustered defenders, then gain value from casualties and fallen ground | Spread out, focus fragile supports, and avoid feeding isolated losses into the Veined's growth |

The Cruths, northern people, and desert humans give the player recognizable
human opponents and allies. The Veined provide the clear monster-like faction.
Desert beasts and spirits can make the desert roster uncanny without making all
desert people monsters. A future roster could split the desert alliance only if
the campaign needs a distinct human-versus-spirit conflict.

## Ability roles and combination rules

Keep standard attacks easy to read. Put exceptional area and displacement effects
on a small number of signature units, character powers, or once-per-battle
abilities. The existing ability data already supports zones, statuses, push and
pull effects, and several character-driven combos; the test should first use
those systems before adding broad new rules.

### Area effects

- **Area strike:** damages a small, clearly shown set of occupied hexes. It is
  less damaging per target than a focused attack and rewards catching a cluster.
- **Hazard zone:** threatens hexes over time or when entered. It controls space
  and enables movement choices, rather than delivering the full value instantly.
- **Area support:** buffs or protects nearby allies. Its value falls when the
  formation spreads or the bearer is displaced.
- Always show affected cells, valid targets, expected damage or condition, and
  whether allies can be hit before the player commits.

### Forced movement

- Push, pull, and slide each need a tactical purpose: break a formation, expose a
  target, move a unit into or out of a hazard, or open a route to an objective.
- Forced movement should respect occupied cells, board edges, and obstacles.
  The current engine already stops movement at these blockers.
- A basic push should not also deal a full attack's damage unless its damage is
  reduced to pay for the extra control. Do not combine high damage, long range,
  reliable displacement, and a hard disable in one cheap action.
- Keep a visible response window: placement, range, cooldown, duration, or a
  vulnerable caster should give the opposing player a chance to prevent or answer
  the setup.

### Combo examples to test

| Setup | Follow-up | What makes it fun | Counterplay to preserve |
|---|---|---|---|
| Cruths or character pulls a target out of a shield line | Riders hit the exposed or marked target | Rewards target choice and timing | Guard the flank, screen the puller, or keep the line loose |
| Desert hazard or caltrops controls a crossing | Ranged unit pressures the detour; infantry holds the safe lane | Makes terrain and route choice matter | Use another crossing, destroy the obstacle if allowed, or wait for the zone to expire |
| Ice defender pushes an attacker away from a protected unit | Shooters or another defender punish the lost position | Turns defense into a proactive answer | Attack from range, approach from two sides, or force the defender to spend its ability elsewhere |
| Veined zone or area attack catches a tightly packed group | A fast unit follows up on a weakened stack | Creates a dangerous but readable monster turn | Spread out, remove the zone source, and avoid clustering around a casualty |

The target is **one clear setup and one useful follow-up**, not a chain of several
effects that removes an opposing stack before it can act. A combo should be
stronger than either action alone, but spending two actions and occupying useful
positions should be its cost.

## Balance guardrails

Treat these as initial test limits, not permanent laws:

1. **One signature job per unit.** A unit can be durable, fast, a strong area
   threat, or a reliable displacer; avoid giving one unit the best version of
   several jobs at once.
2. **Area value trades against focus damage.** Hitting multiple units is not a
   free damage multiplier. Start with reduced per-target damage and measure
   actual value against common stack sizes.
3. **Control has a cost.** Range, cooldown, limited uses, setup time, or weaker
   direct damage should account for the value of moving an enemy.
4. **No permanent lock.** Immobilization and other lost-turn effects should be
   short, avoidable, or limited-use. Repeated control must not keep one stack from
   acting through a whole battle.
5. **Formation should be a choice.** Auras and area support reward grouping, but
   the enemy must have a credible way to punish a clump; spreading out must also
   carry a cost, such as weaker protection or slower support.
6. **Compare at equal army value.** Use the skirmish budget checks and rotate
   starting side so map advantage and roster value are not confused.

## Test realms

Build or configure these repeatable test battles. Keep army budgets, character
levels, terrain, deployment rules, and random seeds recorded. Use both human
players for qualitative tests; use computer battles for broad matchup screening.

| Test realm | Board and setup | Question |
|---|---|---|
| **Open Field** | Broad lanes, sparse obstacles, armies deployed at equal distance | Do fast factions get first contact without making slow factions helpless? |
| **Narrow Ford** | One or two viable crossings, obstacle and hazard placement enabled | Are push and zones useful without making the crossing impossible to contest? |
| **Broken Ground** | Several routes, cover and obstacles, uneven approach lanes | Can positioning and displacement create choices beyond a straight advance? |
| **The Press** | Both armies have a durable front and vulnerable support units | Can players protect or expose targets, and does displacement create a readable opening? |
| **The Swarm** | One side has many low-cost stacks; the other has a small elite force | Does area damage help against numbers without making low-cost armies unusable? |
| **The Dead Ground** | A few corpses or fallen stacks appear over the course of the battle | Does the Veined's consumption loop create pressure without snowballing from one early loss? |

### Test matrix

Run each faction against each other faction at equal budget, including both
starting sides. Test three roster shapes per faction:

- **Balanced:** front line, damage, mobility, and support.
- **Focused:** several units supporting one signature job (area, control, speed,
  defense, or attrition).
- **Combo:** one setup unit and one or two plausible follow-up units, with the
  rest of the roster chosen normally.

For early screening, target 20 battles per matchup, roster shape, and side
orientation, using a fixed seed list. This is a practical first sample, not a
claim of statistical certainty. Human play sessions should then test the most
surprising matchups and gather short notes on memorable turns, confusing effects,
and whether each player felt they had an answer.

## What to record

- Win rate by faction, side, map, and roster shape.
- Battle length, stacks lost, and value of troops lost.
- Damage dealt and received by each unit and ability.
- Area hits per use; damage and kills per affected stack.
- Push / pull / slide uses, distance moved, blocked movement, and whether the
  movement created a follow-up attack or prevented one.
- Status or zone effects applied, turns lost, and damage prevented or enabled.
- Combo frequency and conversion: how often a setup led to a meaningful
  follow-up, and how often the target had a reasonable response.
- Player notes: strongest moment, most frustrating moment, and an ability or unit
  they wanted to try next.

## Tuning triggers

Use the first test cycle to identify outliers, then tune one variable at a time.
As rough flags, investigate any faction that wins below **40%** or above **60%**
across a reasonably broad equal-budget sample; any ability that decides more than
one quarter of its battles; and any control effect that frequently denies a
stack an entire turn without a clear response. These flags prompt diagnosis, not
automatic nerfs: inspect map, side, composition, and player skill first.

If an ability is rarely used, first check whether its purpose and targets are
clear, whether the UI shows the result, and whether it competes with a better
action on the same turn. Increase its strength only if those checks do not
explain the low use. If a combo dominates, reduce the largest source of value
(usually range, area, duration, damage, or setup reliability) before removing
the combo's identity.

## Recommended first implementation pass

1. Keep the current basic attacks and core movement rules.
2. Select one area-pressure tool and one displacement tool for the initial
   playable rosters; avoid giving every faction both immediately.
3. Give every tested faction at least one understandable response to each tool
   (spacing, range, defense, obstacle use, or removal of the source).
4. Add the test realms and recordable scenario armies to the skirmish workflow.
5. Run the matrix, review both numeric results and player notes, then tune.
6. Expand the roster only after each faction has a clear job and at least one
   viable answer to the others.

The first decision after the test should be whether the faction identities and
combo rules are enjoyable. Exact damage, radius, range, and cooldown values
should follow that evidence rather than be treated as settled in this report.
