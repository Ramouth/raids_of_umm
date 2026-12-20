extends SceneTree
## Control in a real battle screen, by clicks and keys (docs/special_characters.md,
## "Redesign proposal"): a once-per-battle zone laid on a hex and greyed once used,
## an enemy thrown into it (a slide: target, then destination, Esc going back a
## step), an enemy walking into it, free steps with Done, roots (immobilized), a
## strike that marks (target, then standing hex) with the matching badges, and the
## zone going out. Hotseat, so the test gives the enemy's orders too: nothing is
## left to the AI's choices. Data: tests/control_fixture.gd (not the class data).
## Run with --headless --script res://tests/control_smoke.gd

const CombatView = preload("res://scripts/combat.gd")
const Fixture = preload("res://tests/control_fixture.gd")
var failures := 0
var view: Control

func _initialize() -> void:
    create_timer(180).timeout.connect(func(): push_error("Control smoke timed out"); quit(1))
    _run.call_deferred()

func check(condition: bool, message: String) -> void:
    if not condition:
        failures += 1
        push_error("FAIL: " + message)

func _run() -> void:
    view = CombatView.new()
    view.data_dir = Fixture.write()
    root.add_child(view)
    await process_frame
    view.animation_speed = 0.02
    var encounter := {"guards": Fixture.GUARDS, "seed": 3, "control": {"player": "human", "enemy": "human"}}
    check(view.begin(Fixture.ARMY, encounter, "Control test"), "The control fixture battle starts")
    await _idle()
    # Two deployments, each behind the hand-over cover.
    for side in 2:
        if view.handover.visible: click_button(view.handover.get_node("Ready"))
        await process_frame
        click_button(view.begin_button)
        await _idle()
    check(not view._deploying() and view.state.result == "ongoing", "Both sides have deployed")
    var warden := _key_of("ctl_warden")
    var hurler := _key_of("ctl_hurler")
    var posts := _keys_of("ctl_post")
    check(warden != "" and hurler != "" and posts.size() == 2, "The fixture army is on the field")
    if failures > 0:
        _finish()
        return
    var e0: String = posts[0]
    var e1: String = posts[1]

    # ── Round 1, the Warden: Fire Pots, a once-per-battle zone on a hex ──────────
    await _until_active(warden)
    var pots := _button("ctl_fire_pots")
    check(pots != null and "once a battle" in pots.text and not pots.disabled, "Fire Pots is offered as a once-per-battle power: " + (pots.text if pots else "none"))
    click_button(pots)
    await process_frame
    check(view._ability_id == "ctl_fire_pots" and view.board.ability_mode and not view.board.ability_targets.is_empty(), "Pressing it lights the hexes it may be laid on")
    _key(KEY_ESCAPE)
    await process_frame
    check(view._ability_id == "" and not view.board.ability_mode, "Esc puts it down")
    click_button(_button("ctl_fire_pots"))
    await process_frame
    var spot := _zone_spot(view.units[e0].cell, view.units[e1].cell)
    check(not spot.is_empty(), "A free hex two steps from the first enemy")
    click_cell(spot)
    await _idle()
    var zones: Array = view.state.get("zones", [])
    check(zones.size() == 1 and zones[0].kind == "fire" and spot in zones[0].cells, "The zone is laid on the hex clicked")
    check(spot in view.board.zone_cells() and view.board.zones_at(spot).size() == 1, "The board draws the zone's hexes")
    check(int(zones[0].get("rounds_left", 0)) == 2, "It lasts this round and two more")
    check(_logged("lays Fire Pots"), "The log says the zone was laid and what it does")
    var fire_cells: Array = view.board.zone_cells()

    # ── The Hurler: throw the enemy into the fire (target, then destination) ─────
    await _until_active(hurler)
    var hurl := _button("ctl_hurl")
    check(hurl != null and not hurl.disabled, "Hurl is offered")
    click_button(hurl)
    await process_frame
    check(view.units[e0].cell in view.board.ability_targets, "The enemy it can throw is lit")
    click_cell(view.units[e0].cell)
    await process_frame
    var landing: Array = view._second_cells(view._active_ability("ctl_hurl"), "slide", "to")
    check(view._ability_step == "to" and view.board.ability_targets == landing and not landing.is_empty(), "Clicking the enemy lights where it may be put")
    check(view.board.ability_anchor == view.units[e0].cell, "The chosen enemy is ringed")
    _key(KEY_ESCAPE)
    await process_frame
    check(view._ability_id == "ctl_hurl" and view._ability_step == "" and view.units[e0].cell in view.board.ability_targets, "Esc goes back to choosing the target")
    click_cell(view.units[e0].cell)
    await process_frame
    var dest: Array = []
    for cell in view.board.ability_targets:
        if cell in fire_cells: dest = cell
    check(not dest.is_empty(), "The fire is within the throw")
    if not dest.is_empty():
        _hover(dest)
        await process_frame
        check("into Fire Pots" in view.status.get_parsed_text(), "Pointing at a hex in the fire says it lands there: " + view.status.get_parsed_text())
        var before_hp := int(view.units[e0].hp)
        click_cell(dest)
        await _idle()
        check(view.units[e0].cell == dest, "The enemy is thrown where it was put")
        check(_logged("by Hurler, to where Hurler chose") and _logged("is thrown into Fire Pots"), "The log says it was thrown, into the fire")
        check(int(view.units[e0].hp) < before_hp, "The fire hurt it")
        check("weakened" in view.units[e0].conditions and "WEAK" in view.board.condition_tags(e0), "Weakened: the engine says so and its badge shows it")

    # ── The rest of round 1: the second enemy walks into the fire ────────────────
    var walked := false
    while view.state.result == "ongoing" and int(view.state.round) == 1:
        var active: String = view.state.active
        if active == e1 and not walked:
            var into: Array = []
            for cell in fire_cells:
                if cell in view.state.reachable and view._unit_at(cell).is_empty(): into = cell
            check(not into.is_empty(), "The second enemy can reach the fire")
            if into.is_empty(): break
            _hover(into)
            await process_frame
            check("into Fire Pots" in view.status.get_parsed_text(), "Walking into the fire is warned: " + view.status.get_parsed_text())
            var sets := _count("walks into Fire Pots")
            click_cell(into)
            await _idle()
            walked = true
            check(view.units[e1].cell == into and _count("walks into Fire Pots") > sets, "Walking into the zone sets it off")
        else:
            _key(KEY_D)
            await _idle()
    check(walked, "The second enemy walked into the fire")

    # ── Round 2, the Warden: the spent power is greyed; Rally Blast's free steps ─
    await _until_active(warden)
    pots = _button("ctl_fire_pots")
    check(pots != null and pots.disabled and "used" in pots.text, "Fire Pots is greyed once used: " + (pots.text if pots else "none"))
    check("Once per battle (used)" in view.inspection.get_parsed_text(), "The panel says it was used")
    click_button(_button("ctl_rally"))
    await _idle()
    check(view._stepping() and view.steps_done.visible and not view.defend.visible, "Free steps: Done replaces Defend")
    check(not view.board.step_keys.is_empty() and not view.board.ability_targets.is_empty(), "The stacks that may step are ringed, the chosen one's hexes lit")
    check("FREE STEPS" in view.status.get_parsed_text(), "The status line explains the free steps")
    var stepper: String = view.board.step_keys[0]
    var step_to: Array = view.board.ability_targets[0]
    var lines: int = view.history.size()
    click_cell(step_to)
    await _idle()
    if view.bridge.has_method("free_step"):
        check(view.units[stepper].cell == step_to and _logged("takes a free step"), "A lit hex takes the free step")
    else:
        check(_logged("UmmCombat.free_step is missing"), "Without the bridge's free_step the player is told to press Done")
    check(view.history.size() > lines, "The click is answered in the log")
    if view._stepping():
        click_button(view.steps_done)
        await _idle()
    check(not view._stepping() and view.defend.visible, "Done ends the free steps; the battle goes on")
    check(view.state.active != warden, "Rally Blast ended the Warden's turn")

    # ── The Hurler: Grasping Roots, immobilized ──────────────────────────────────
    await _until_active(hurler)
    hurl = _button("ctl_hurl")
    check(hurl != null and hurl.disabled and "used" in hurl.text, "Hurl is greyed once used")
    click_button(_button("ctl_roots"))
    await process_frame
    click_cell(view.units[e1].cell)
    await _idle()
    check("immobilized" in view.units[e1].conditions and "IMMOBILE" in view.board.condition_tags(e1), "Roots: immobilized, with its badge")
    check(_logged("is IMMOBILIZED"), "The log says what immobilized does")

    # ── Round 3, the Warden: Challenge (target, then where to strike from), a mark ─
    await _until_active(warden)
    var challenge := _active("ctl_challenge")
    var aim: Dictionary = {}
    for entry in challenge.get("strike_from", []):
        if entry.get("from", []).size() > 1: aim = entry
    check(not aim.is_empty(), "Challenge has a target with several standing hexes")
    if not aim.is_empty():
        var target_key: String = view._unit_at(aim.target).get("key", "")
        click_button(_button("ctl_challenge"))
        await process_frame
        click_cell(aim.target)
        await process_frame
        check(view._ability_step == "from" and view.board.ability_targets == aim.from, "Clicking the enemy lights where the Warden may strike from")
        check("strike from" in view.status.get_parsed_text(), "The status line says to pick the standing hex")
        _key(KEY_ESCAPE)
        await process_frame
        check(view._ability_step == "" and view._ability_id == "ctl_challenge", "Esc goes back to choosing the target")
        click_cell(aim.target)
        await process_frame
        var stand: Array = aim.from[aim.from.size() - 1]
        click_cell(stand)
        await _idle()
        check(view.units[warden].cell == stand, "The Warden struck from the hex chosen")
        check(str(view.units[target_key].get("marked_by", "")) == warden, "The target is marked by the Warden")
        check(view.board.mark_badge(target_key) == "marked" and view.board.mark_badge(warden) == "marker", "The marked stack and its marker wear the same sign")
        check("slowed" in view.units[target_key].conditions and "SLOWED" in view.board.condition_tags(target_key), "The blow slowed it too")
        check(_logged("is MARKED by Warden"), "The log says what the mark does")
        _hover(view.units[target_key].cell)
        await process_frame
        var panel: String = view.inspection.get_parsed_text()
        check("MARKED by Warden" in panel and "SLOWED" in panel and "walks at most 2 hexes" in panel, "Pointing at it explains the mark and the condition: " + panel)
        _hover(view.units[warden].cell)
        await process_frame
        check("Has marked" in view.inspection.get_parsed_text(), "The marker's panel names whom it marked")
        check("target sign" in view.legend.get_parsed_text() and "SLOWED" in view.legend.get_parsed_text() and "zone" in view.legend.get_parsed_text(), "The key names the zone, the badges and the mark: " + view.legend.get_parsed_text())
        check(view.legend.get_content_height() <= view.legend.size.y, "…and still fits its place")

    # ── The zone goes out after round 3 ──────────────────────────────────────────
    var guard := 0
    while view.state.result == "ongoing" and int(view.state.round) <= 3 and guard < 40:
        guard += 1
        _key(KEY_D)
        await _idle()
    check(view.state.get("zones", []).is_empty() and view.board.zones().is_empty(), "The zone is gone after its rounds")
    check(_logged("goes out"), "The log says the zone went out")
    _finish()

func _finish() -> void:
    if failures > 0 or OS.has_environment("CONTROL_SMOKE_LOG"):
        for line in view.history: print("  log: ", line)
    print("Control smoke: %s" % ("PASS" if failures == 0 else "%d failure(s)" % failures))
    quit(0 if failures == 0 else 1)

# ── Helpers ───────────────────────────────────────────────────────────────────

func _idle() -> void:
    await process_frame
    var deadline := Time.get_ticks_msec() + 20000
    while view.busy and Time.get_ticks_msec() < deadline: await process_frame
    await process_frame

## Every other stack defends (key D) until `key` acts.
func _until_active(key: String) -> void:
    var guard := 0
    while view.state.result == "ongoing" and view.state.active != key and guard < 30:
        guard += 1
        _key(KEY_D)
        await _idle()
    check(view.state.active == key, "%s gets its turn" % key)
    await process_frame

func _key_of(id: String) -> String:
    var found := _keys_of(id)
    return found[0] if not found.is_empty() else ""

func _keys_of(id: String) -> Array:
    var out: Array = []
    for unit in view.state.units:
        if unit.id == id or str(unit.get("sc_class", "")) == id: out.append(unit.key)
    return out

func _button(id: String) -> Button:
    for button in view.ability_buttons():
        if str(button.get_meta("ability", "")) == id: return button
    return null

func _active(id: String) -> Dictionary:
    return view._active_ability(id)

## A free hex two steps from the first enemy and at least two from the second, so
## the throw can reach it and the second enemy can walk into the line.
func _zone_spot(first: Array, second: Array) -> Array:
    for cell in view._active_ability("ctl_fire_pots").get("targets", []):
        if view._unit_at(cell).is_empty() and CombatView._hex_distance(cell, first) == 2 and CombatView._hex_distance(cell, second) >= 2:
            return cell
    return []

func _logged(text: String) -> bool:
    return _count(text) > 0

func _count(text: String) -> int:
    var n := 0
    for line in view.history:
        if text in line: n += 1
    return n

func click_button(button: Button) -> void:
    if button == null: return
    var event := InputEventMouseButton.new()
    event.pressed = true
    event.button_index = MOUSE_BUTTON_LEFT
    event.position = button.get_global_transform_with_canvas() * (button.size / 2)
    root.push_input(event, true)
    event = event.duplicate()
    event.pressed = false
    root.push_input(event, true)

func click_cell(cell: Array) -> void:
    var event := InputEventMouseButton.new()
    event.pressed = true
    event.button_index = MOUSE_BUTTON_LEFT
    event.position = view.board.get_global_transform_with_canvas() * view.board.cell_point(cell)
    root.push_input(event, true)
    event = event.duplicate()
    event.pressed = false
    root.push_input(event, true)

func _hover(cell: Array) -> void:
    var motion := InputEventMouseMotion.new()
    motion.position = view.board.get_global_transform_with_canvas() * view.board.cell_point(cell)
    root.push_input(motion, true)

func _key(code: Key) -> void:
    var press := InputEventKey.new()
    press.keycode = code
    press.physical_keycode = code
    press.pressed = true
    root.push_input(press)
