extends SceneTree
## Screenshots of the map skirmish for the user to look at. Not part of CI.
## Run (with a display): godot --path godot --position 4000,4000 --script res://tests/map_skirmish_capture.gd -- <out_dir>
## Saves (.png): map_skirmish_setup (the setup screen), map_skirmish_start (Twin
## Fords, day 1, your turn), map_skirmish_computer_turn (its banner while it plays),
## map_skirmish_enemy_hero (the fixture map: the computer's hero in sight, in its
## colour), map_skirmish_attacked (the pop-up when the computer attacks you),
## map_skirmish_defend (the defence on the battle screen), map_skirmish_hotseat_cover
## (the hand-over between two players) and map_skirmish_winner (the result screen).

const Fixture = preload("res://tests/versus_fixture.gd")
const BattleReport = preload("res://scripts/battle_report.gd")
const DIR := "user://map_skirmish_capture"
const STRONG := [{"id": "painted_blade", "count": 60}, {"id": "woad_runner", "count": 80}, {"id": "cruth_slinger", "count": 40}]
var game: Node

func _initialize() -> void:
	create_timer(280).timeout.connect(func(): push_error("Map skirmish capture timed out"); quit(1))
	_run.call_deferred()

func _shot(name: String) -> void:
	for i in 6: await process_frame
	await RenderingServer.frame_post_draw
	var dir: String = OS.get_cmdline_user_args()[0] if not OS.get_cmdline_user_args().is_empty() else OS.get_user_data_dir()
	root.get_texture().get_image().save_png(dir.path_join(name + ".png"))

func _run() -> void:
	DisplayServer.window_set_flag(DisplayServer.WINDOW_FLAG_NO_FOCUS, true)
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
	root.size = Vector2i(1920, 1080)
	DirAccess.make_dir_recursive_absolute(DIR)
	game = load("res://scenes/game.tscn").instantiate()
	game.skip_intro = true
	game.save_dir = DIR
	root.add_child(game)
	await process_frame
	game._menu_layer.find_child("Action_map_skirmish", true, false).pressed.emit()
	await process_frame
	await _shot("map_skirmish_setup")
	game.map_skirmish_setup().start_button.pressed.emit()
	await _until(func(): return game.adventure != null and game.adventure.turn_label != null)
	var scene: Node2D = game.adventure
	await _shot("map_skirmish_start")
	scene.end_turn()
	await process_frame
	await _shot("map_skirmish_computer_turn")
	await _until(func(): return not scene._ai_running and not scene.turn_busy, 30000)

	# The fixture map: the computer's hero in sight, then its attack on a weak hero.
	scene = await _fixture(["human", "ai"])
	scene.army = STRONG.duplicate(true)
	for stack in STRONG:
		scene.transfer(Fixture.WEST, str(stack.id), int(stack.count) - (1 if str(stack.id) == "woad_runner" else 0), true)
	await _walk(scene, Vector2i(0, 0))
	scene.center_hero()
	await _shot("map_skirmish_enemy_hero")
	scene.end_turn()
	await _until(func(): return is_instance_valid(scene.popup), 20000)
	await _shot("map_skirmish_attacked")
	if is_instance_valid(scene.popup): scene.popup.choose(0)
	await _until(func(): return is_instance_valid(scene.battle))
	if is_instance_valid(scene.battle):
		var battle: Control = scene.battle
		while battle.busy: await process_frame
		await _shot("map_skirmish_defend")

	# Hotseat: the cover between the players.
	scene = await _fixture(["human", "human"])
	scene.close_handover()
	scene.end_turn()
	await _shot("map_skirmish_hotseat_cover")

	# Attack the computer's hero and win.
	scene = await _fixture(["human", "ai"])
	scene.army = STRONG.duplicate(true)
	await _walk(scene, Vector2i(0, 0))
	await _walk(scene, Fixture.EAST, false)
	await _until(func(): return is_instance_valid(scene.battle))
	if is_instance_valid(scene.battle):
		var battle: Control = scene.battle
		await _auto(battle)
		battle.return_button.pressed.emit()
		for i in 60:
			var top: Control = scene.screens.top()
			if top != null and top is BattleReport: top.close()
			await process_frame
			if top != null and top.name == "WinnerScreen": break
	await _until(func(): return scene.screens.top() != null and scene.screens.top().name == "WinnerScreen")
	await _shot("map_skirmish_winner")
	quit()

func _fixture(control: Array) -> Node2D:
	if is_instance_valid(game._menu_layer): game._menu_layer.queue_free()
	game.start_map_skirmish(Fixture.write(DIR), "", control)
	await _until(func(): return game.adventure != null and game.adventure.turn_label != null and not game.adventure._ai_running)
	await process_frame
	return game.adventure

func _walk(scene: Node2D, cell: Vector2i, arrive := true) -> void:
	await _until(func(): return not scene.turn_busy and not is_instance_valid(scene.popup))
	scene.click_cell(cell)
	scene.click_cell(cell)
	if arrive: await _until(func(): return not scene.hero.moving, 8000)
	for i in 10:
		if is_instance_valid(scene.popup): scene.popup.choose(0)
		await process_frame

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

func _until(condition: Callable, timeout_ms := 8000) -> void:
	var deadline := Time.get_ticks_msec() + timeout_ms
	while not condition.call() and Time.get_ticks_msec() < deadline:
		await process_frame
