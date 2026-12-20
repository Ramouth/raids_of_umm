# Unit animation in Godot

[Half-speed comparison](../../reports/cruth-motion.avi) · [Pose sheet](../../reports/cruth-motion.png) · [Cruths V1–V3](../../reports/cruth-motion-versions.avi) · [Giantkin V1–V3](../../reports/giantkin-motion-versions.avi) · [Unit directions](battle-direction.html)

All five full crews and seven additional Tomb Courts units have independent motion sheets in `godot/themes/battle/motion/`. Each of the 42 sheets contains eight movement poses, four attack poses and four damage reactions. The native engine still decides combat outcomes. Death uses the board fade.

## Review clips

| Crew | Review ID | Units | Preset comparison |
|---|---|---|---|
| Cruths | `cruths` | 7 | [Video](../../reports/cruth-motion-versions.avi) |
| Giantkin | `giantkin` | 7 | [Video](../../reports/giantkin-motion-versions.avi) |
| Reedfolk | `reedfolk` | 7 | [Video](../../reports/reedfolk-motion-versions.avi) |
| The Veined | `below` | 7 | [Video](../../reports/below-motion-versions.avi) |
| Tomb Courts | `symmachy` | 7 | [Video](../../reports/symmachy-motion-versions.avi) |
| Additional Tomb Courts units | `symmachy_extended` | 7 | [Video](../../reports/symmachy_extended-motion-versions.avi) |

V2 remains the default. Both Tomb Courts groups use the same faction timing. Older encounters using `mummy` and `djinn` share the Royal Mummy and Wind Djinn motions.

## Replace or add a unit

1. Use the same unit or active character class ID as the combat snapshot. Keep the standing portrait in the existing battle art registry for the board at rest and the initiative bar.
2. Put a transparent PNG under `godot/themes/battle/motion/`. Enable mipmaps in the Godot importer. Paint the figure facing right. Keep the scale consistent across poses.
3. Duplicate a nearby `.tres` in the Godot editor and name it `<unit_id>.tres` in the motion folder. Point **Sheet** to the new texture. The name of this resource is the lookup key. More than one unit can reference the same texture.
4. For each pose, set **Regions** to the source rectangle in pixels, ordered by index. The shape and number of rows are unrestricted. A replacement PNG with identical registration can use the existing rectangles. Otherwise remeasure each pose, including weapon tips.
5. Set **Reference Height** to the source height of a normal standing pose. All frames share that scale. The bottom centre of each rectangle sits at the feet. Use **Pose Offsets** for local corrections, keyed by zero-based pose index. Offsets are source pixels, with positive Y pointing down. Negative Y lifts airborne poses. Horizontal offsets mirror automatically.
6. Set **Walk**, **Attack** and **Hit** to lists of region indices. Repeat an index to hold a pose longer. **Contact** is the index within the attack list where the weapon connects or the projectile leaves. Allow at least one preceding frame. **Windup** and **Recovery** cover the parts before and from contact, and **Melee Reach** scales how far a melee attacker leans forward at contact. **Seconds Per Hex** sets A→B travel duration independently of **Walk Cycle Seconds** (how long one full walk clip cycle takes); multi-hex moves advance the stride phase continuously so feet never reset at hex boundaries. **Hit Seconds** sets the damage recoil duration. Times are in seconds at normal playback speed.
7. Global parametric timing controls live in `battle_motion.gd`:
   - `animation_speed` (higher moves A→B and acts faster; `travel_seconds = seconds_per_hex / animation_speed`)
   - `fluidity` (higher cycles walk frames faster; lower gives calmer, slower feet; `stride_cycle_seconds = walk_cycle_seconds / fluidity`)
   - `PRESETS` (`v1`, `v2`, `v3`) and per-faction `FACTION_PROFILES` (`cruths`, `giantkin`, `reedfolk`, `below`, `symmachy`) combine cleanly on top of each unit's base `.tres` timings.
   - Set `UMM_MOTION_PRESET=v1|v2|v3`, `UMM_ANIMATION_SPEED=<float>`, or `UMM_FLUIDITY=<float>` when launching Godot to playtest directly, or override `Figure.tuning` per instance.
   - Use `python3 scripts/build_motion_assets.py extract-refs <dir>` and `process <unit_id> <raw_sheet>` to convert 4×4 painted sheets on transparent or light backgrounds into transparent `1254×1254` PNGs + `.tres` resources.
8. For shooters, set **Projectile** and **Release**. Release is the right-facing hand position relative to the hex centre in board pixels. Disable **Slash** for blunt impacts. Use **Ability Poses** to map a power ID to a temporary sprite from the battle art registry. Carnyx raises the horn for his calls and returns to a lowered horn at rest.
9. Restart the encounter to pick up changed resources. Check both directions, short and long movement, retaliation and death at normal and accelerated speed.

## Ownership and fallback

- `battle_motion.gd` holds the shared resource and caches immutable atlas views. The clips can have different lengths. Invalid rectangles, clip indices or timing values cause a warning and fallback.
- `battle_figure.gd` owns the current pose per stack. It keeps the feet aligned and can cancel the recovery when another action starts. A figure returns to its portrait when the board synchronizes.
- `combat_board.gd` owns the hex position, labels and effects. Movement drives the pose and the board position with the same tween. For melee, the figure reaches forward while its base stays planted. For a shot, the board waits for release and flight. The damage event selects the actual victim, including a bodyguard.
- A unit without a motion resource uses the existing movement, lunge and damage flash. An explicit art override takes precedence when creating the figure. Replacing a unit ID or changing its side in an existing slot rebuilds its actor.

## Review and test

Run the three-preset comparison at normal battle speed using any review ID above. Each figure travels four hexes, strikes, returns, strikes again and recoils. The original Cruths slow-motion review is also available.

```sh
./scripts/run_godot.sh --windowed --resolution 1280x800 --script res://tests/cruth_motion_versions_capture.gd -- --faction=reedfolk
./scripts/run_godot.sh --windowed --resolution 1280x800 --script res://tests/cruth_motion_capture.gd
./scripts/run_godot.sh --headless --script res://tests/battle_motion_smoke.gd
```

For a playable review choose **Battle skirmish**, select any faction and choose **Deploy full crews**. Ranged and close attacks share a pose sequence. Only ranged events launch a projectile.

## Spell animation

[Watch seven examples](../../reports/spell-motion.avi) or run the scripted review with `./scripts/run_godot.sh --windowed --resolution 1280x800 --script res://tests/spell_capture.gd`. The same script runs as a headless check in `scripts/verify.sh`.

- `CombatSession` forwards the action type on ability use and the power ID and shot flag on the actual blow. A character can fire a ranged power even when their ordinary attack is melee. The ability announcement leaves the windup and release to the blow event.
- `combat_board.gd` runs the existing figure animation for the windup, with the horn pose where available. It uses the engine's aim, impact and affected cells. A missed blast gets no impact animation. The board distinguishes a newly placed zone from a later trigger on a single cell.
- `spell_fx.gd` draws short-lived effects in board coordinates. The stage controls charge, flight, lob, impact, splash or zone placement. Add colours in `PALETTE` and shapes in the matching drawing function. Combat playback speed scales the tweens. Related powers share visual effects.
