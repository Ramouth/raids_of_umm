extends SceneTree
## Screenshots of the battle skirmish for the user to look at. Not part of CI.
## Run (with a display): godot --path godot --position 4000,4000 --script res://tests/skirmish_capture.gd -- <out_dir>
## A smaller window: ... -- <out_dir> 1366x768 saves the stills up to skirmish_effects only,
## each with the size in its name (skirmish_effects_1366x768.png), and stops.
## Saves (.png): skirmish_menu, skirmish_setup, skirmish_builder, skirmish_builder_choice,
## skirmish_builder_over_budget, skirmish_deploy, skirmish_ability_ready (a button before it is
## pressed), skirmish_ability_unavailable (a shut button and its reason), skirmish_ability_targets
## (a friend-targeted ability being aimed), skirmish_ability_enemy_target (an enemy-targeted one),
## skirmish_effects (mid-battle, several effects active), skirmish_battle_over and skirmish_result (after a battle fought to the end),
## skirmish_handover, skirmish_builder_suggested, skirmish_hotseat_cover, skirmish_hotseat_deploy,
## skirmish_hotseat_cover_p2, skirmish_hotseat_deploy_p2 and skirmish_hotseat_turn.

func _initialize() -> void:
    create_timer(280).timeout.connect(func(): push_error("Skirmish capture timed out"); quit(1))
    _run.call_deferred()

## "" at the usual 1920 x 1080; "_1366x768" when a smaller window was asked for.
var suffix := ""
## What is photographed: the window, or (a smaller window asked for) a viewport of
## exactly that size the game runs in, since a window manager may refuse to shrink the window.
var stage: Viewport

func _shot(name: String) -> void:
    for i in 6: await process_frame
    var dir: String = OS.get_cmdline_user_args()[0] if not OS.get_cmdline_user_args().is_empty() else OS.get_user_data_dir()
    stage.get_texture().get_image().save_png(dir.path_join(name + suffix + ".png"))

func _settled(battle: Control) -> void:
    while battle.busy: await process_frame

func _human(battle: Control) -> void:
    while battle.busy or (battle.state.result == "ongoing" and not battle._deploying() and not battle._human_turn()): await process_frame

## How many standing stacks carry effect chips now.
func _chipped(battle: Control) -> Array:
    return battle.state.units.filter(func(unit): return int(unit.count) > 0 and not battle.board.chip_texts(unit.key).is_empty())

## Puts troop `id` in `slot` and buys as many as `share` of the gold the engine
## says is left pays for (at least one). Returns the count.
func _afford(screen: Control, slot: int, id: String, share: float) -> int:
    screen.set_slot_unit(slot, id)
    screen.set_count(slot, 1)
    var dir: String = ProjectSettings.globalize_path(screen.data_dir)
    var left := int(screen.check_army(screen.armies[screen.building]).get("left", 0))
    var each := int(JSON.parse_string(screen.bridge.skirmish_check(dir, JSON.stringify([{"id": id, "count": 1}]), 0)).get("cost", 0))
    var count := 1 + maxi(0, int(floor(left * share / maxf(each, 1.0))))
    screen.set_count(slot, count)
    return count

func _run() -> void:
    DisplayServer.window_set_flag(DisplayServer.WINDOW_FLAG_NO_FOCUS, true)
    DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)   # an off-screen window is not paced by the compositor
    root.size = Vector2i(1920, 1080)
    stage = root
    if OS.get_cmdline_user_args().size() > 1:
        var asked: PackedStringArray = OS.get_cmdline_user_args()[1].split("x")
        var small := SubViewport.new()
        small.size = Vector2i(int(asked[0]), int(asked[1]))
        small.render_target_update_mode = SubViewport.UPDATE_ALWAYS
        root.add_child(small)
        stage = small
        suffix = "_" + OS.get_cmdline_user_args()[1]
    var game: Node = load("res://scenes/game.tscn").instantiate()
    game.skip_intro = true
    game.save_dir = "user://skirmish_capture"
    stage.add_child(game)
    await process_frame
    await _shot("skirmish_menu")
    game._menu_layer.find_child("Action_skirmish", true, false).pressed.emit()
    await process_frame
    var screen: Control = game.skirmish_screen()
    await _shot("skirmish_alpha")
    screen.page.get_node("Mode").pressed.emit()
    screen.battle_seed = 7
    screen.suggest_seed = 11
    screen.animation_speed = 0.02
    # The purse: the smallest of the catalogue's that pays for the two characters and a small body
    # of troops at the engine's prices (no gold is written here: the data may reprice anything).
    var dir: String = ProjectSettings.globalize_path(screen.data_dir)
    var core := [{"id": "woad_runner", "count": 8}, {"id": "cruth_slinger", "count": 4},
        {"class": "cruth_booster", "level": 1, "branches": []}, {"class": "cruth_defender", "level": 2, "branches": []}]
    var need := int(JSON.parse_string(screen.bridge.skirmish_check(dir, JSON.stringify(core), 0)).get("cost", 0))
    var purses: Array = screen.catalog.budgets.map(func(value): return int(value))
    purses.sort()
    var purse: int = purses[-1]
    for value in purses:
        if value >= need:
            purse = value
            break
    var gold: OptionButton = screen.page.get_node("Form/Budget")
    for item in gold.item_count:
        if int(gold.get_item_metadata(item)) == purse:
            gold.select(item)
            gold.item_selected.emit(item)
    await _shot("skirmish_setup")
    screen.show_build(0)
    screen.set_slot_class(3, "cruth_booster")   # an enemy-targeted ability
    screen.set_slot_class(2, "cruth_defender")
    screen.set_level(2, 2)
    var runners := _afford(screen, 0, "woad_runner", 0.6)
    _afford(screen, 1, "cruth_slinger", 1.0)
    screen.set_level(2, 2)                        # last touched: the details panel shows the defender
    await _shot("skirmish_builder_choice")        # level 2, no path taken yet: the choice is open
    var paths: Array = screen._open_choices(screen.armies[0][2])
    screen.choose_branch(2, str(paths[0].choice[0].id))
    await _shot("skirmish_builder")
    screen.set_count(0, 999)                      # the most a row takes: over any purse the catalogue offers
    await _shot("skirmish_builder_over_budget")
    screen.set_count(0, runners)
    await process_frame
    if not screen.confirm_army():
        push_error("Skirmish capture: the army was refused: %s" % str(screen.last_check.get("error", "")))
        quit(1)
        return
    var battle: Control = screen.battle
    await _settled(battle)
    battle._set_place_key("p0")
    await _shot("skirmish_deploy")
    battle._set_place_key("")
    battle.give_orders()
    # The battle, turn by turn: the player's abilities go through their buttons (a still of each
    # kind of moment the first time it comes up); every other turn the engine's AI plays.
    var taken := {}
    for turn in 120:
        await _human(battle)
        if battle.state.result != "ongoing" or int(battle.state.round) > 7: break
        # The log on a blow against a special character (one figure: its health, or that it falls).
        if not taken.has("character_log") and battle.history.slice(-4).any(func(line: String): return "is down to" in line or " falls" in line):
            taken["character_log"] = true
            await _shot("skirmish_log_character")
        # The warning over the field when it needs two lines.
        if not taken.has("long_warning") and battle.warning.size.y > 24.0:
            taken["long_warning"] = true
            await _shot("skirmish_warning_two_lines")
        var open: Array = battle.ability_buttons().filter(func(button): return not button.disabled)
        var shut: Array = battle.ability_buttons().filter(func(button): return button.disabled)
        if not shut.is_empty() and not taken.has("unavailable"):
            taken["unavailable"] = true
            shut[0].mouse_entered.emit()   # the pointer on it: the status line gives the reason
            await _shot("skirmish_ability_unavailable")
            shut[0].mouse_exited.emit()
        if not taken.has("effects") and int(battle.state.round) >= 2 and _chipped(battle).size() >= 4:
            taken["effects"] = true
            var shown: Dictionary = _chipped(battle)[0]
            battle._cell_hovered(Vector2i(shown.cell[0], shown.cell[1]), true)
            await _shot("skirmish_effects")
            battle._cell_hovered(Vector2i.ZERO, false)
            if not suffix.is_empty():
                quit()
                return
        if open.is_empty():
            battle.issue("ai")
            continue
        var ability: Dictionary = battle._active_ability(open[0].get_meta("ability"))
        if not taken.has("ready"):
            taken["ready"] = true
            await _shot("skirmish_ability_ready")
        open[0].pressed.emit()
        if battle.board.ability_mode:
            var still := "skirmish_ability_enemy_target" if str(ability.targeting) == "enemy" else ("skirmish_ability_targets" if str(ability.targeting) == "friend" else "")
            if not still.is_empty() and not taken.has(still):
                taken[still] = true
                battle._cell_hovered(Vector2i(ability.targets[0][0], ability.targets[0][1]), true)
                await _shot(still)
                battle._cell_hovered(Vector2i.ZERO, false)
            battle.use_ability(str(ability.id), Vector2i(ability.targets[0][0], ability.targets[0][1]))
        await _settled(battle)
    for wanted in ["unavailable", "effects", "ready", "skirmish_ability_enemy_target", "skirmish_ability_targets"]:
        if not taken.has(wanted): push_warning("Skirmish capture: no moment for '%s' came up in this battle" % wanted)
    # Fought to the end, so the result has real losses.
    if battle.state.result == "ongoing": battle.auto_button.button_pressed = true
    while battle.state.result == "ongoing" or battle.busy: await process_frame
    await _shot("skirmish_battle_over")
    battle.return_button.pressed.emit()
    await process_frame
    await _shot("skirmish_result")
    # Hotseat: the hand-over between the two purchases, the cover before each deployment, a named turn.
    screen.show_setup()
    screen.set_opponent("human")
    screen.show_build(0)
    screen.fill_suggested()
    await process_frame
    await process_frame
    screen.confirm_army()
    await _shot("skirmish_handover")
    screen.show_build(1)
    screen.fill_suggested()
    await process_frame
    await process_frame
    await _shot("skirmish_builder_suggested")
    screen.confirm_army()
    battle = screen.battle
    await _settled(battle)
    await _shot("skirmish_hotseat_cover")
    battle.close_handover()
    await _shot("skirmish_hotseat_deploy")
    battle.give_orders()
    await _settled(battle)
    await _shot("skirmish_hotseat_cover_p2")
    battle.close_handover()
    await _shot("skirmish_hotseat_deploy_p2")
    battle.give_orders()
    await _human(battle)
    await _shot("skirmish_hotseat_turn")
    quit()
