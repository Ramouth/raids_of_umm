extends SceneTree
## Run: godot --headless --audio-driver Dummy --path godot --script res://tests/map_skirmish_smoke.gd
## The map skirmish as a player meets it, through the real game root:
## 1. Main menu -> Map skirmish -> setup (map list, opponent, side) -> Start on
##    Twin Fords against the computer: whose turn it is, the side panel, no
##    campaign UI, a march that takes the sawmill, F5, End turn (button) -> the
##    computer's turn (banner, input blocked, Fast) -> handed back on day 2;
##    End turn (E) -> Skip -> day 3; F9 loads day 1 back.
## 2. A small fixture map (tests/versus_fixture.gd): the player attacks the
##    computer's hero (the battle screen fields the attacker's army), wins,
##    takes its town, and the winner screen names the side and the day; Back
##    to menu.
## 3. The computer attacks the player's weak hero: a pop-up says so, the battle
##    opens with the player commanding the defender, it is settled through
##    resolve_side_battle and the computer's turn goes on to hand-back.
## 4. Hotseat: the hand-over cover before each player's turn, the second
##    player's own view, and a side battle both players command.
## Army changes through scene.army are fixture setup (how strong a side is),
## not a player action.

const Fixture = preload("res://tests/versus_fixture.gd")
const BattleReport = preload("res://scripts/battle_report.gd")
const DIR := "user://map_skirmish_smoke"
const SAWMILL := Vector2i(-12, 3)
const STRONG := [{"id": "painted_blade", "count": 60}, {"id": "woad_runner", "count": 80}, {"id": "cruth_slinger", "count": 40}]
var failures := 0
var game: Node

func _initialize() -> void:
	create_timer(420.0).timeout.connect(func():
		push_error("Map skirmish smoke timed out")
		quit(1))
	_run.call_deferred()

func check(condition: bool, message: String) -> void:
	if not condition:
		failures += 1
		push_error("FAIL: " + message)

func _run() -> void:
	DirAccess.make_dir_recursive_absolute(DIR)
	for file in ["map_skirmish.save.json"]:
		if FileAccess.file_exists(DIR.path_join(file)): DirAccess.remove_absolute(DIR.path_join(file))
	game = load("res://scenes/game.tscn").instantiate()
	game.skip_intro = true
	game.save_dir = DIR
	root.add_child(game)
	await process_frame
	await _twin_fords()
	await _attack_and_win()
	await _defend()
	await _hotseat()
	await _play_symmachy()
	_finish()

# ── 1. Twin Fords against the computer ───────────────────────────────────────

func _twin_fords() -> void:
	var entry: Button = game._menu_layer.find_child("Action_map_skirmish", true, false)
	check(entry != null and not entry.disabled, "The main menu offers Map skirmish")
	if entry == null: return
	_press(entry)
	await process_frame
	var setup: Control = game.map_skirmish_setup()
	check(setup != null, "Map skirmish opens its setup screen")
	if setup == null: return
	var titles: Array = setup.maps.map(func(m): return str(m.title))
	check("Twin Fords" in titles, "Twin Fords is listed: %s" % str(titles))
	for m in setup.maps:
		var parsed: Variant = JSON.parse_string(FileAccess.get_file_as_string(m.path))
		check(parsed is Dictionary and parsed.has("skirmish"), "Only maps with a skirmish key are listed: %s" % m.path)
	check(load_button(setup).disabled, "Load saved skirmish is unavailable without a save")
	_pick(setup.side_pick, 1)
	check(setup.choice().control == ["ai", "human"], "Playing Symmachy makes side 0 the computer's: %s" % str(setup.choice().control))
	check("Symmachy" in setup.note.text, "The note says which faction you play: " + setup.note.text)
	_pick(setup.opponent_pick, 1)
	check(setup.choice().control == ["human", "human"] and setup.side_pick.disabled, "Hotseat: both sides human, no side to pick")
	check("Player 2 plays Symmachy" in setup.note.text, "The hotseat note names who plays what: " + setup.note.text)
	_pick(setup.opponent_pick, 0)
	_pick(setup.side_pick, 0)
	check(setup.choice().control == ["human", "ai"], "You play the Cruths against the computer")
	_press(setup.start_button)
	await _until(func(): return game.adventure != null and game.adventure.turn_label != null and not game.adventure._ai_running)
	var scene: Node2D = game.adventure
	check(scene != null and scene.is_skirmish(), "Start opens the map in skirmish mode")
	if scene == null: return
	await process_frame
	check(scene.turn_label.text == "YOUR TURN  ·  Cruths", "The turn label says it is your turn: " + scene.turn_label.text)
	var rows := _side_rows(scene)
	check(rows.size() == 2 and rows[0].begins_with("You (Cruths)") and rows[1].begins_with("Computer (Symmachy)"), "The side panel lists both sides: %s" % str(rows))
	check("1 town" in rows[0], "Your side holds its home town: " + rows[0])
	check("Day 1" in scene._day_label.text, "The day is shown: " + scene._day_label.text)
	for name in ["Quests", "Party", "Realm"]:
		check(not scene.sidebar.get_node(name).visible, "No campaign button in a skirmish: " + name)
	_key(KEY_Q)
	_key(KEY_M)
	await process_frame
	check(not scene.quest_log.visible and scene.screens.depth() == 0, "Q and M open no quest log or realm screen")
	check(scene._end_day_button.text.begins_with("End turn") and not scene._end_day_button.disabled, "The sidebar offers End turn")
	check(scene.fog.owner_colors.get(1) == scene.side_color(0), "Your banners fly your side's colour")

	await _walk(scene, SAWMILL)
	check(scene.hero.cell == SAWMILL, "The hero marches to the West Sawmill")
	check(scene._owned_site(SAWMILL), "The sawmill flies your banner")
	await _clear_popups(scene)
	_key(KEY_F5)
	await process_frame
	check(FileAccess.file_exists(game.skirmish_save_path()), "F5 saves the skirmish")

	check(scene.end_turn_button.visible and not scene.end_turn_button.disabled, "The side panel offers End turn")
	_click_button(scene.end_turn_button)
	await process_frame
	await process_frame
	check(scene._ai_running and scene.ai_banner.visible, "Ending the turn starts the computer's turn, with its banner")
	check(scene.turn_label.text.begins_with("COMPUTER'S TURN"), "The turn label says it is the computer's turn: " + scene.turn_label.text)
	check("COMPUTER'S TURN" in scene._ai_label.text, "The banner says the computer is playing: " + scene._ai_label.text)
	check(not scene.end_turn(), "End turn is refused while the computer plays")
	check(scene.end_turn_button.disabled, "The End turn button is shut while the computer plays")
	check("is playing its turn" in scene.notice.text, "The notice says the computer is playing: " + scene.notice.text)
	_focus(scene, SAWMILL + Vector2i(1, 0))
	_map_click(scene, SAWMILL + Vector2i(1, 0))
	await process_frame
	check(scene._planned == scene.NO_CELL, "A map click plans nothing during the computer's turn")
	_press(scene.ai_banner.find_child("Fast", true, false))
	check(scene.ai_fast, "The Fast toggle speeds the computer up")
	await _until(func(): return not scene._ai_running and not scene.turn_busy, 30000)
	check(not scene._ai_running and not scene.ai_banner.visible, "The computer hands the turn back")
	check(scene.turn_label.text == "YOUR TURN  ·  Cruths" and int(scene.state.day) == 2, "Day 2 is yours: %s, day %d" % [scene.turn_label.text, int(scene.state.day)])
	check("your turn" in scene.notice.text, "The notice says it is your turn: " + scene.notice.text)

	_key(KEY_E)
	await process_frame
	await process_frame
	check(scene._ai_running, "E ends the turn too")
	_press(scene.ai_banner.find_child("Skip", true, false))
	await _until(func(): return not scene._ai_running and not scene.turn_busy, 30000)
	check(int(scene.state.day) == 3 and scene.is_my_turn(), "Skip plays the computer's turn out: day %d" % int(scene.state.day))

	_key(KEY_F9)
	await _until(func(): return int(scene.state.day) == 1)
	await process_frame
	check(int(scene.state.day) == 1 and scene.hero.cell == SAWMILL, "F9 loads the saved day 1 at the sawmill")
	check(scene.state.get("versus", false) and scene.is_my_turn() and scene.turn_label.text.begins_with("YOUR TURN"), "The loaded game is still the skirmish, your turn")
	game.return_to_menu()
	await process_frame
	var again: Control = null
	_press(game._menu_layer.find_child("Action_map_skirmish", true, false))
	await process_frame
	again = game.map_skirmish_setup()
	check(again != null and not load_button(again).disabled, "With a save, the setup offers Load saved skirmish")
	if again != null:
		_press(load_button(again))
		await _until(func(): return game.adventure != null and game.adventure.turn_label != null)
		await process_frame
		check(game.adventure != null and game.adventure.hero.cell == SAWMILL and int(game.adventure.state.day) == 1, "Load saved skirmish resumes it from the menu")
	game.return_to_menu()
	await process_frame

# ── 2. Attack the computer's hero, take its town, win ───────────────────────

func _start_fixture(control: Array) -> Node2D:
	var map := Fixture.write(DIR)
	if is_instance_valid(game._menu_layer): game._menu_layer.queue_free()
	game.start_map_skirmish(map, "", control)
	await _until(func(): return game.adventure != null and game.adventure.turn_label != null)
	await process_frame
	return game.adventure

func _attack_and_win() -> void:
	var scene := await _start_fixture(["human", "ai"])
	if scene == null: return
	await _until(func(): return not scene._ai_running)
	scene.army = STRONG.duplicate(true)
	check(scene.side_info(1).get("hero") == null and not (scene._side_markers.has(1) and scene._side_markers[1].visible), "The computer's hero starts out of sight")
	await _walk(scene, Vector2i(0, 0))
	var marker: Node2D = scene._side_markers.get(1)
	check(marker != null and marker.visible and scene.side_at(Fixture.EAST) == 1, "The computer's hero is drawn on its town")
	if marker != null:
		check(marker.get_child(0).color != scene._own_ring.color, "The other side's hero has its own colour")
		check(marker.get_node("Name").text == "Computer (Symmachy)", "It is named: " + marker.get_node("Name").text)
	scene._inspect(Fixture.EAST)
	check("Computer (Symmachy)'s hero" in scene.sidebar.get_node("Inspection").text, "Hovering it says whose hero it is")
	await _walk(scene, Fixture.EAST, false)
	await _until(func(): return is_instance_valid(scene.battle))
	var battle: Control = scene.battle
	check(battle != null, "Moving onto the enemy hero opens the battle")
	if battle == null: return
	var fielded: Array = battle.state.units.filter(func(u): return u.player).map(func(u): return str(u.id))
	check(fielded == ["painted_blade", "woad_runner", "cruth_slinger"], "You command your own army: %s" % str(fielded))
	var foes: Array = battle.state.units.filter(func(u): return not u.player).map(func(u): return str(u.id))
	check("levy_spearman" in foes, "The other side fields its Symmachy army: %s" % str(foes))
	await _auto(battle)
	check(battle.state.result == "victory", "The strong army wins")
	_press(battle.return_button)
	await _until(func(): return scene.is_showing_report())
	check(scene.is_showing_report(), "The battle's result screen follows")
	await _close_reports(scene)
	check(scene.state.get("encounter") == null, "The side battle is settled")
	check(bool(scene.side_info(1).get("hero_beaten", false)), "The computer's hero is beaten")
	check("hero beaten" in _side_rows(scene)[1] or "OUT OF THE WAR" in _side_rows(scene)[1], "The side panel says so: " + _side_rows(scene)[1])
	check(not marker.visible, "A beaten hero leaves the map")
	for attempt in 6:
		if scene.check_winner(): break
		if scene.is_my_turn() and scene.state.get("encounter") == null:
			await _walk(scene, Fixture.EAST, false)
		if is_instance_valid(scene.battle):
			await _auto(scene.battle)
			_press(scene.battle.return_button)
			await process_frame
			await _close_reports(scene)
		elif scene.is_my_turn() and int(scene.state.get("winner", -1)) < 0 and not scene.hero.moving:
			await _clear_popups(scene)
			scene.end_turn()
			await _until(func(): return not scene._ai_running and scene.is_my_turn(), 30000)
	await _until(func(): return _winner(scene) != null)
	var screen := _winner(scene)
	check(screen != null, "Taking the last town shows the winner screen")
	if screen == null: return
	check("Cruths" in screen.heading and "Victory" in screen.heading, "It names the winning side: " + screen.heading)
	check(("day %d" % int(scene.state.day)) in screen.body and "Computer (Symmachy)" in screen.body, "It names the day and who is out: " + screen.body)
	check(scene.turn_label.text.ends_with("HAS WON"), "The turn label names the winner: " + scene.turn_label.text)
	_press(screen.find_child("MainMenu", true, false))
	await process_frame
	check(is_instance_valid(game._menu_layer) and game.adventure == null, "Back to menu returns to the main menu")

# ── 3. The computer attacks: the player defends ──────────────────────────────

func _defend() -> void:
	var scene := await _start_fixture(["human", "ai"])
	if scene == null: return
	await _until(func(): return not scene._ai_running)
	# Fixture: a strong garrison stays home (the garrison screen's transfer), one woad runner rides out.
	scene.army = STRONG.duplicate(true)
	for stack in STRONG:
		var count := int(stack.count) - (1 if str(stack.id) == "woad_runner" else 0)
		check(scene.transfer(Fixture.WEST, str(stack.id), count, true).get("ok", false), "Troops stay in West Hold's garrison: " + str(stack.id))
	check(scene.army == [{"id": "woad_runner", "count": 1, "bitten": false}] or scene.army.size() == 1, "One woad runner rides out: %s" % str(scene.army))
	await _walk(scene, Vector2i(0, 0))
	await _clear_popups(scene)
	scene.end_turn()
	await _until(func(): return is_instance_valid(scene.popup), 20000)
	check(is_instance_valid(scene.popup) and scene.popup.title == "Your hero is attacked", "A pop-up says your hero is attacked")
	if is_instance_valid(scene.popup):
		check("Computer (Symmachy)" in scene.popup.flavour and "You command the defence" in scene.popup.flavour, "It says who attacks and that you defend: " + scene.popup.flavour)
		var pending: Dictionary = scene.state.get("encounter", {})
		check(pending.get("defending", false), "The snapshot's battle is the player's defence")
		scene.popup.choose(0)
	await _until(func(): return is_instance_valid(scene.battle))
	var battle: Control = scene.battle
	check(battle != null, "To battle opens the defence")
	if battle == null: return
	var mine: Array = battle.state.units.filter(func(u): return u.player).map(func(u): return [str(u.id), int(u.count)])
	check(mine == [["woad_runner", 1]], "You command the defender's army: %s" % str(mine))
	var foes: Array = battle.state.units.filter(func(u): return not u.player).map(func(u): return str(u.id))
	check("levy_spearman" in foes, "The computer commands the attacker's army: %s" % str(foes))
	check(battle.heading.text == "DEFEND AGAINST THE SYMMACHY", "The battle is titled as a defence: " + battle.heading.text)
	await _auto(battle)
	check(battle.state.result == "defeat", "One woad runner falls to the attack")
	_press(battle.return_button)
	await _until(func(): return scene.is_showing_report())
	check(bool(scene.side_info(0).get("hero_beaten", false)) and not scene.hero.visible, "Your beaten hero leaves the map")
	check("hero beaten" in _side_rows(scene)[0], "The side panel says your hero is beaten: " + _side_rows(scene)[0])
	check(scene.state.get("encounter") == null, "The defence is settled through resolve_side_battle")
	await _close_reports(scene)
	await _until(func(): return not scene._ai_running and scene.is_my_turn() and not scene.turn_busy, 30000)
	check(scene.is_my_turn() and int(scene.state.day) == 2, "The computer finishes its turn and hands back day 2")
	check(scene.hero.visible and scene.hero.cell == Fixture.WEST and scene.army.is_empty(), "Your hero rides out again from West Hold, with no troops")
	check("no troops" in scene.notice.text, "The notice says what to do with no troops: " + scene.notice.text)
	game.return_to_menu()
	await process_frame

# ── 4. Hotseat ───────────────────────────────────────────────────────────────

func _hotseat() -> void:
	var scene := await _start_fixture(["human", "human"])
	if scene == null: return
	check(scene.handover.visible, "Hotseat opens behind the hand-over cover")
	check(scene._handover_label.text.begins_with("PLAYER 1 (CRUTHS): YOUR TURN"), "It names player 1: " + scene._handover_label.text)
	_press(scene.handover.find_child("Ready", true, false))
	check(not scene.handover.visible, "Show my turn lifts the cover")
	check(scene.turn_label.text == "PLAYER 1'S TURN  ·  Cruths", "The turn label names player 1: " + scene.turn_label.text)
	_key(KEY_E)
	await process_frame
	check(scene.handover.visible and scene._handover_label.text.begins_with("PLAYER 2 (SYMMACHY): YOUR TURN"), "Ending the turn covers the screen for player 2: " + scene._handover_label.text)
	check(scene.viewer_side() == 1 and scene.hero.cell == Fixture.EAST, "Behind the cover the map is player 2's view")
	_key(KEY_E)
	await process_frame
	check(scene.active_side() == 1, "Keys do nothing while the cover is up")
	_press(scene.handover.find_child("Ready", true, false))
	scene.army = STRONG.duplicate(true)   # fixture: player 2 strong enough to fight
	await _walk(scene, Vector2i(0, 0))
	await _walk(scene, Fixture.WEST, false)
	await _until(func(): return is_instance_valid(scene.battle))
	var battle: Control = scene.battle
	check(battle != null, "Player 2 attacking player 1's hero opens a battle")
	if battle == null: return
	check(battle._hotseat(), "Both players command their army in a side battle (the battle screen's hotseat)")
	check(battle.side_names.get("enemy", "") == "Player 1 (Cruths)", "The defender is named: %s" % str(battle.side_names))
	while battle.busy: await process_frame
	for i in 2:   # each side places behind the battle's own cover
		if battle._deploying():
			battle.close_handover()
			battle.give_orders()
			while battle.busy: await process_frame
	battle.animation_speed = 0.01
	while battle.state.result == "ongoing":
		if not battle.busy and battle._human_turn() and not battle.auto_button.button_pressed:
			battle.auto_button.button_pressed = true
		await process_frame
	while battle.busy: await process_frame
	_press(battle.return_button)
	await _until(func(): return scene.is_showing_report())
	await _close_reports(scene)
	check(scene.state.get("encounter") == null, "The hotseat side battle is settled")
	check(scene.viewer_side() == 1 and scene.is_my_turn(), "It is still player 2's turn after the battle")
	game.return_to_menu()
	await process_frame

# ── 5. Playing Symmachy: the computer moves first ────────────────────────────

func _play_symmachy() -> void:
	_press(game._menu_layer.find_child("Action_map_skirmish", true, false))
	await process_frame
	var setup: Control = game.map_skirmish_setup()
	if setup == null: return
	_pick(setup.side_pick, 1)
	check("The computer moves first" in setup.note.text, "The note says the computer moves first: " + setup.note.text)
	_press(setup.start_button)
	await _until(func(): return game.adventure != null and game.adventure.turn_label != null)
	var scene: Node2D = game.adventure
	check(scene.viewer_side() == 1, "The map is the Symmachy player's view from the start")
	await _until(func(): return not scene._ai_running and not scene.turn_busy and scene.is_my_turn(), 30000)
	check(scene.turn_label.text == "YOUR TURN  ·  Symmachy", "After the computer's first turn it is yours: " + scene.turn_label.text)
	check(scene.hero.cell == Vector2i(10, -5) and scene._owned_town(Vector2i(10, -5)), "Your hero stands in East Hold, which is yours")
	check(scene.sidebar.get_node("HeroTitle").text == "Symmachy Commander", "The sidebar names your faction's commander")
	game.return_to_menu()
	await process_frame

# ── helpers ──────────────────────────────────────────────────────────────────

func _finish() -> void:
	print("Map skirmish smoke: ", "PASS" if failures == 0 else "%d failures" % failures)
	quit(failures)

func load_button(setup: Control) -> Button:
	return setup.find_child("Action_load", true, false)

func _winner(scene: Node2D) -> Control:
	var top: Control = scene.screens.top()
	return top if top != null and top.name == "WinnerScreen" else null

func _side_rows(scene: Node2D) -> Array:
	return scene._sides_box.get_children().map(func(row): return str(row.get_node("Text").text).replace("\n", " / "))

## Plans and walks to `cell` with two clicks; with `arrive`, waits for the hero to stop.
func _walk(scene: Node2D, cell: Vector2i, arrive := true) -> void:
	await _until(func(): return not scene.turn_busy and not is_instance_valid(scene.popup))
	_focus(scene, cell)
	_map_click(scene, cell)
	await process_frame
	_map_click(scene, cell)
	await process_frame
	if arrive: await _until(func(): return not scene.hero.moving, 8000)

func _focus(scene: Node2D, cell: Vector2i) -> void:
	scene._stop_zoom()
	var offset: Vector2 = (scene._map_focus() - scene.get_viewport_rect().size * 0.5) / scene.camera.zoom
	scene.camera.position = UmmMapData.cell_to_world(cell) - offset
	scene.camera.force_update_scroll()

func _map_click(scene: Node2D, cell: Vector2i) -> void:
	var click := InputEventMouseButton.new()
	click.button_index = MOUSE_BUTTON_LEFT
	click.pressed = true
	click.position = scene.get_canvas_transform() * UmmMapData.cell_to_world(cell)
	root.push_input(click, true)

func _clear_popups(scene: Node2D) -> void:
	for i in 20:
		if is_instance_valid(scene.popup): scene.popup.choose(0)
		if scene.screens.depth() > 0 and scene.screens.top() is BattleReport: scene.screens.top().close()
		if scene.dialogue.is_speaking(): scene.dialogue.skip_all()
		await process_frame

func _close_reports(scene: Node2D) -> void:
	for i in 30:
		var top: Control = scene.screens.top()
		if top != null and top is BattleReport: top.close()
		await process_frame
		if not scene.is_showing_report() and i > 2: break

func _auto(battle: Control) -> void:
	battle.animation_speed = 0.01
	while battle.busy: await process_frame
	if battle._deploying():
		battle.give_orders()
		while battle.busy: await process_frame
	if battle._opening() > 0:
		battle.skip_orders_button.pressed.emit()
		while battle.busy: await process_frame
	battle.auto_button.button_pressed = true
	while battle.busy or battle.state.result == "ongoing": await process_frame

func _pick(option: OptionButton, index: int) -> void:
	option.select(index)
	option.item_selected.emit(index)

func _press(button: BaseButton) -> void:
	if button == null:
		check(false, "A button the test needs is missing")
		return
	if button is CheckButton: button.button_pressed = not button.button_pressed
	else: button.pressed.emit()

## A left click at the button's centre, through the viewport like a mouse.
func _click_button(button: Button) -> void:
	var at := button.get_global_transform_with_canvas() * (button.size / 2.0)
	for down in [true, false]:
		var event := InputEventMouseButton.new()
		event.button_index = MOUSE_BUTTON_LEFT
		event.pressed = down
		event.position = at
		root.push_input(event, true)

func _key(code: Key) -> void:
	for down in [true, false]:
		var press := InputEventKey.new()
		press.keycode = code
		press.physical_keycode = code
		press.pressed = down
		root.push_input(press)

func _until(condition: Callable, timeout_ms := 8000) -> void:
	var deadline := Time.get_ticks_msec() + timeout_ms
	while not condition.call() and Time.get_ticks_msec() < deadline:
		await process_frame
