extends SceneTree
## Visual check of control in battle (zones, conditions, marks, slides, free steps,
## once-per-battle powers greyed when spent). Not a pass/fail on looks.
## Run (with a display): godot --path godot --position 4000,4000 --script res://tests/control_capture.gd -- <out_dir>
## Data: tests/control_fixture.gd. Hotseat, so the script orders both sides.
##   control_free_steps   Rally Blast: the stacks that may step ringed, one's hexes lit, Done
##   control_slide_pick   Hurl: the enemy chosen (gold ring), where it may land lit, the fire zone
##   control_strike_from  Challenge: the enemy chosen, the hexes to strike from lit
##   control_marks        a marked, slowed, weakened stack hovered (its panel), the marker's sign,
##                        a dazed and immobilized stack, the zone with its rounds plate
##   control_spent        the Warden's turn: Fire Pots and Rally Blast greyed, "used"

const CombatView = preload("res://scripts/combat.gd")
const Fixture = preload("res://tests/control_fixture.gd")
var view: Control

func _initialize() -> void:
    _run.call_deferred()

func _shot(name: String) -> void:
    for i in 8: await process_frame
    var dir: String = OS.get_cmdline_user_args()[0] if not OS.get_cmdline_user_args().is_empty() else OS.get_user_data_dir()
    root.get_texture().get_image().save_png(dir.path_join(name + ".png"))

func _run() -> void:
    DisplayServer.window_set_flag(DisplayServer.WINDOW_FLAG_NO_FOCUS, true)
    root.size = Vector2i(1920, 1080)
    view = CombatView.new()
    view.data_dir = Fixture.write()
    root.add_child(view)
    await process_frame
    view.animation_speed = 0.05
    if not view.begin(Fixture.ARMY, {"guards": Fixture.GUARDS, "seed": 3, "control": {"player": "human", "enemy": "human"}}, "Control: the Warden and the Hurler"):
        push_error("The control fixture battle did not start")
        quit(1)
        return
    await _idle()
    for side in 2:
        view.close_handover()
        view.give_orders()
        await _idle()
    view.close_handover()
    var warden := _key_of("ctl_warden")
    var hurler := _key_of("ctl_hurler")
    var posts: Array = []
    for unit in view.state.units:
        if unit.id == "ctl_post": posts.append(unit.key)
    var e0: String = posts[0]
    var e1: String = posts[1]
    # Round 1: Rally Blast, free steps.
    await _until(warden)
    view.press_ability("ctl_rally")
    await _idle()
    _point(view.units[view.board.step_keys[0]].cell if not view.board.step_keys.is_empty() else [])
    await _shot("control_free_steps")
    view.end_free_steps()
    await _idle()
    await _until(hurler)
    view.press_ability("ctl_roots")
    view._aim_click(view.units[e1].cell)
    await _idle()
    # Round 2: Fire Pots two hexes from the first enemy, then Hurl it in.
    await _until(warden)
    view.press_ability("ctl_fire_pots")
    var spot: Array = []
    for cell in view._active_ability("ctl_fire_pots").get("targets", []):
        if spot.is_empty() and view._unit_at(cell).is_empty() and CombatView._hex_distance(cell, view.units[e0].cell) == 2 and CombatView._hex_distance(cell, view.units[e1].cell) >= 2: spot = cell
    view._aim_click(spot)
    await _idle()
    await _until(hurler)
    view.press_ability("ctl_hurl")
    view._aim_click(view.units[e0].cell)
    var dest: Array = []
    for cell in view.board.ability_targets:
        if cell in view.board.zone_cells(): dest = cell
    _point(dest)
    await _shot("control_slide_pick")
    if not dest.is_empty(): view._aim_click(dest)
    await _idle()
    # Round 3: Challenge (the standing hex picked), then Stun Stone on the rooted enemy.
    await _until(warden)
    view.press_ability("ctl_challenge")
    var aim: Dictionary = {}
    for entry in view._active_ability("ctl_challenge").get("strike_from", []):
        if entry.target == view.units[e0].cell: aim = entry
    if not aim.is_empty():
        view._aim_click(aim.target)
        if view._ability_step == "from":
            _point(aim.from[0])
            await _shot("control_strike_from")
            view._aim_click(aim.from[0])
    await _idle()
    await _until(hurler)
    view.press_ability("ctl_stun")
    view._aim_click(view.units[e1].cell)
    await _idle()
    _point(view.units[e0].cell)
    await _shot("control_marks")
    await _until(warden)
    _point([])
    await _shot("control_spent")
    quit()

func _key_of(id: String) -> String:
    for unit in view.state.units:
        if str(unit.get("sc_class", "")) == id or unit.id == id: return unit.key
    return ""

func _idle() -> void:
    await process_frame
    var deadline := Time.get_ticks_msec() + 20000
    while view.busy and Time.get_ticks_msec() < deadline: await process_frame
    await process_frame

## Everyone else defends until `key` acts.
func _until(key: String) -> void:
    var guard := 0
    while view.state.result == "ongoing" and view.state.active != key and guard < 30:
        guard += 1
        view.issue("defend")
        await _idle()

## The pointer over a hex, as a player's would be (hover text, forecast).
func _point(cell: Array) -> void:
    if cell.is_empty():
        view._cell_hovered(Vector2i.ZERO, false)
        return
    view._pointer = view.board.cell_point(cell)
    view._cell_hovered(Vector2i(cell[0], cell[1]), true)
