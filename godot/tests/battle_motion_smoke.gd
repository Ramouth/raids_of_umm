extends SceneTree
## Exercise the same board events as the native bridge, including stack replacement.
const Board := preload("res://scripts/combat_board.gd")
const Figure := preload("res://scripts/battle_figure.gd")
const Motion := preload("res://scripts/battle_motion.gd")
const Review := preload("res://tests/cruth_motion_versions_capture.gd")
const BattleArt := preload("res://scripts/battle_art.gd")
var failures := 0

func check(ok: bool, message: String) -> void:
    if not ok:
        push_error(message)
        failures += 1

func _initialize() -> void:
    _run.call_deferred()

func _run() -> void:
    var board := Board.new()
    root.add_child(board)
    var a := {"key":"p0", "player":true, "id":"", "cell":[1,1], "hp":50, "unit_hp":10, "count":5}
    var b := {"key":"e0", "player":false, "id":"", "cell":[4,0], "hp":50, "unit_hp":10, "count":5}
    var state := {"units":[a,b]}
    var roster := {}
    for group in Review.FACTIONS:
        for unit in Review.FACTIONS[group].units:
            roster[unit[0]] = {"faction": "symmachy" if group == "symmachy_extended" else group, "shot": unit[2]}
    check(roster.size() == 42, "Five full crews and seven additional Tomb Courts units")
    for id in roster:
        a.id = id
        b.id = id
        board.sync(state)
        var actor: Node2D = board.actors.p0
        var f := actor.get_node("Sprite") as Figure
        var other := board.actors.e0.get_node("Sprite") as Figure
        check(f.motion != null and f.motion == other.motion, id + " shares a valid motion resource")
        if not f.motion: continue
        var rest := Board.unit_texture(id)
        check(f.texture == rest and other.texture == rest, id + " has the right portrait after replacement")
        check(rest != null and rest == BattleArt.sprite(id), id + " starts on the registered standing sheet")
        check(f.motion.faction == roster[id].faction, id + " uses its faction timing")
        check(f.motion.sheet.resource_path.ends_with("/" + id + ".png"), id + " uses its own artwork")
        check(f.motion.walk.size() == 8 and f.motion.attack.size() == 4 and f.motion.hit.size() == 4, id + " has all 16 poses")
        if id == "cruth_booster":
            f.show_ability("war_note")
            check(f.texture != rest, "Carnyx raises his horn for War Note")
            f.rest()
            check(f.texture == rest, "Carnyx lowers the horn after playing")
            f.show_ability("beacon_fire")
            check(f.texture == rest, "Carnyx keeps the horn down for unrelated abilities")
        var foot := f.position.y + f.texture.get_height()*f.scale.y/2
        f.face(Vector2.LEFT)
        f.stride(0.5)
        check(f.flip_h and other.flip_h and f.texture != rest and other.texture == rest, id + " has an independent playhead")
        f.stride(1.5)
        check(f.texture == f.motion.pose(f.motion.walk[4]), id + " wraps continuous stride phase cleanly")
        check(f.motion.travel_seconds(1.0, Motion.preset("v3")) < f.motion.travel_seconds(1.0, Motion.preset("v2")) and f.motion.travel_seconds(1.0, Motion.preset("v2")) < f.motion.travel_seconds(1.0, Motion.preset("v1")), id + " presets order travel speed v3 < v2 < v1")
        check(f.motion.stride_cycle_seconds(1.0, Motion.preset("v1")) < f.motion.stride_cycle_seconds(1.0, Motion.preset("v2")) and f.motion.stride_cycle_seconds(1.0, Motion.preset("v2")) < f.motion.stride_cycle_seconds(1.0, Motion.preset("v3")), id + " presets order foot cadence v1 < v2 < v3")
        check(f.motion.stride_cycles_per_hex(Motion.preset("v2")) < 0.6, id + " decouples foot cycle from single hex travel")
        f.rest()
        check(not f.flip_h and f.texture == rest, id + " returns to the player stance")
        for clip in [f.motion.walk, f.motion.attack, f.motion.hit]:
            check(clip.size() >= 4, id + " has multiple poses")
            for frame in clip:
                check(f.motion.pose(frame).atlas == f.motion.sheet, id + " resolves its own sheet")
        await board.animate({"type":"move","unit":"p0","target":"","path":[[2,1],[3,0]]}, 0.10)
        check(actor.position == Board.cell_point([3,0]) and f.texture == rest, id + " ends at destination")
        var from := actor.position
        var shot: bool = roster[id].shot
        await board.animate({"type":"attack","unit":"p0","target":"e0","flanked":false,"ranged":shot}, 0.25)
        if not shot:
            check(f.texture == f.motion.pose(f.motion.attack[f.motion.contact]), id + " contacts at the configured pose")
        check(actor.position == from, id + " keeps its board anchor")
        await board.animate({"type":"damage","unit":"p0","target":"","damage":5}, 0.25)
        check(actor.get_meta("hp") == 45 and f.texture == rest and actor.modulate == Color.WHITE, id + " recovers after damage")
        check(is_equal_approx(foot, f.position.y + f.texture.get_height()*f.scale.y/2), id + " resets its baseline")
        await other.strike(Vector2.LEFT * 70, false, 0.2)
        check(other.flip_h, id + " attacks to the left")
        board.sync(state)
        await process_frame
        check(other.texture == rest and other.flip_h, id + " resets during recovery")
    for alias in BattleArt.ALIASES:
        a.id = alias
        board.sync({"units":[a]})
        check(board.actors.p0.get_node("Sprite").motion == load("res://themes/battle/motion/%s.tres" % BattleArt.ALIASES[alias]), alias + " shares canonical motion")
    a.id = "skeleton_warrior"
    board.sync({"units":[a]})
    check(board.actors.size() == 1 and board.actors.p0.get_node("Sprite").motion == null, "Removed stacks and static unit fallback")
    Art.override("unit.teulu", "units/armoured_warrior_idle.png")
    a.id = "teulu"
    board.sync({"units":[a]})
    check(board.actors.p0.get_node("Sprite").motion == null, "Overridden art suppresses the original sheet")
    Art.clear_overrides()
    board.queue_free()
    await process_frame
    print("Battle motion smoke: ", "PASS" if failures == 0 else "FAIL")
    quit(0 if failures == 0 else 1)
