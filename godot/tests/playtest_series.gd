extends SceneTree
## After staging assets and building UmmCombat, run with
## --headless --path godot --script res://tests/playtest_series.gd

const Screen = preload("res://scripts/skirmish_screen.gd")
const Notebook = preload("res://scripts/playtest_series.gd")
var screen: Screen
var failures := 0

func _initialize() -> void:
    create_timer(90).timeout.connect(func(): quit(1))
    _run.call_deferred()

func check(ok: bool, message: String) -> void:
    if ok: return
    push_error(message)
    failures += 1

func _concede() -> void:
    var view: Control = screen.battle
    while view.busy: await process_frame
    view.retreat.pressed.emit()
    view.confirm_retreat.confirmed.emit()
    view.confirm_retreat.hide()
    while view.busy: await process_frame
    var fresh := Notebook.new(screen.catalog.playtests, "ai", screen.playtest_root)
    check(fresh.history.size() == screen._book.history.size(), "Automatic save before the result button")
    check(not fresh.history.back().reviewed, "A pending battle stays a draft")
    view.return_button.pressed.emit()
    await process_frame
    check(screen.phase == "review", "Battle led to review")

func _run() -> void:
    screen = Screen.new()
    screen.animation_speed = 0.02
    screen.playtest_root = "user://test-series-%d-%d" % [OS.get_process_id(), Time.get_ticks_usec()]
    root.add_child(screen)
    await process_frame
    var original := screen.factions.duplicate()
    screen.page.get_node("Playtests").pressed.emit()
    check(screen.page.get_node("Schedule").item_count == 80, "Full schedule")
    screen.page.get_node("Preview/Deploy").pressed.emit()
    await process_frame
    var first := screen.armies.duplicate(true)
    var seed_value := screen.battle_seed
    await _concede()
    screen.page.get_node("fun").select(4)
    screen.page.get_node("Notes").text = "One, two\nÆ Ø Å"
    screen.page.get_node("Reverse").pressed.emit()
    await process_frame
    check(screen.battle_seed == seed_value and screen.armies == [first[1], first[0]], "Same fight in reverse")
    await _concede()
    screen.page.get_node("Continue").pressed.emit()
    await process_frame
    check(screen.page.get_node("Schedule").get_selected_items()[0] == 1, "Continue skips reviewed battles")
    screen.page.get_node("Back").pressed.emit()
    check(screen.factions == original and screen.battle_seed == -1, "Original setup restored")
    screen.open_series()
    var book := screen._book
    check(book.progress().size() == 2 and book.history.size() == 2, "Two saved reviews on reload")
    check(book.latest(0).feedback.notes == "One, two\nÆ Ø Å" and book.latest(0).feedback.fun == "4", "Notes and rating survived")
    screen._show_review(book.latest(0))
    screen.page.get_node("Replay").pressed.emit()
    await process_frame
    await _concede()
    screen.page.get_node("Series").pressed.emit()
    check(book.progress().size() == 2 and book.history.size() == 3, "Replay has a separate review")
    var exported: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(book.export_reviews()))
    check(exported.battles.size() == 3, "Export keeps every attempt")
    var hotseat := Notebook.new(book.games, "human", screen.playtest_root)
    check(hotseat.history.is_empty(), "Hotseat progress is independent")
    hotseat.begin(0)
    hotseat.observe([{"type":"attack", "unit":"p0", "flanked":true, "combo_pct":25},
        {"type":"ability", "unit":"e1", "ability_name":"Crushing Blow"},
        {"type":"attack", "unit":"e1", "collision_pct":25},
        {"type":"damage", "unit":"p0", "damage":12}], 2, true)
    hotseat.finish({"round":3, "battle":book.latest(0).battle})
    var tactics: Dictionary = hotseat.current.tactics
    check(tactics.player.pins == 1 and tactics.player.combo_hits == 1 and tactics.enemy.impacts == 1,
        "Combo bonuses, pins and impacts are separate")
    check(hotseat.current.rounds_with_damage == [2] and hotseat.current.auto_used, "Damage and auto use recorded")
    for notebook in [book, hotseat]:
        for filename in DirAccess.get_files_at(notebook.folder):
            DirAccess.remove_absolute(ProjectSettings.globalize_path(notebook.folder.path_join(filename)))
        DirAccess.remove_absolute(ProjectSettings.globalize_path(notebook.folder))
    DirAccess.remove_absolute(ProjectSettings.globalize_path(screen.playtest_root.path_join(Notebook.VERSION)))
    DirAccess.remove_absolute(ProjectSettings.globalize_path(screen.playtest_root))
    screen.queue_free()
    quit(1 if failures else 0)
