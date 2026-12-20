extends SceneTree
## Demo loop: guards block the pass, battles run through the screen stack,
## the passage mine wins, and losing the army ends the expedition.
## Run with --headless --script res://tests/demo_smoke.gd

const WEEK2_ARMY := [{"id": "levy_spearman", "count": 50}, {"id": "desert_archer", "count": 26},
    {"id": "armoured_warrior", "count": 10}, {"id": "rider_archer", "count": 4}]
const HOME := Vector2i(-11, 6)          # Varenhold
const RIDGE_GUARD := Vector2i(-4, 2)  # the Bridge Wardens on the Coldwater

var failures := 0
var capture := false

func _initialize() -> void:
    create_timer(120).timeout.connect(func(): push_error("Demo smoke timed out"); quit(1))
    _run.call_deferred()

func check(condition: bool, message: String) -> void:
    if not condition:
        failures += 1
        push_error("FAIL: " + message)

## Waits out a walk, pressing OK on any site pop-up as a player would
## (the chest's choice stays open: the test answers it).
func _walk(scene: Node) -> void:
    while scene.hero.moving or (is_instance_valid(scene.popup) and scene.popup != scene._chest_panel):
        if is_instance_valid(scene.popup) and scene.popup != scene._chest_panel: scene.popup.choose(0)
        await process_frame
    # A fight waits for the speaker to finish; click through like a player.
    await process_frame
    if scene.state.get("encounter") != null and scene.dialogue.is_speaking():
        _heard.append_array(scene.dialogue._queue.map(func(l): return str(l.speaker)))
        _heard.append(scene.dialogue._speaker.text)
        scene.dialogue.skip_all()
        await process_frame

func _toward(scene: Node2D, target: Vector2i) -> Vector2i:
    var best: Vector2i = scene.hero.cell
    var best_d := 1 << 30
    for c: Vector2i in scene.data.tiles:
        if not scene.fog.is_explored(c) or not scene.data.is_passable(c) or scene._guarded(c): continue
        var dq := c.x - target.x
        var dr := c.y - target.y
        var d: int = max(abs(dq), abs(dr), abs(dq + dr))
        if d < best_d: best_d = d; best = c
    return best

var _heard: Array = []   # speakers clicked through before fights (upper-cased current + queued)

## Marches on a guard camp (scouting through the fog on the way), ending days
## as needed, and auto-wins every fight.
func _clear_camp(scene: Node2D, cell: Vector2i) -> void:
    for day in 10:
        if not scene._guarded(cell): return
        if not scene.travel_to(cell):             # still in the fog: walk to its edge
            scene.travel_to(_toward(scene, cell))
        await _walk(scene)
        while is_instance_valid(scene.battle):
            await _auto_battle(scene)
            await _walk(scene)
            if scene._guarded(cell): scene.travel_to(cell); await _walk(scene)
        if scene._guarded(cell):
            scene.dialogue.skip_all()
            scene.end_day()
            await _turn_done(scene)

func _capture(label: String) -> void:
    if DisplayServer.get_name() == "headless": return
    await process_frame
    await RenderingServer.frame_post_draw
    var folder := ProjectSettings.globalize_path("res://artifacts")
    DirAccess.make_dir_recursive_absolute(folder)
    root.get_texture().get_image().save_png(folder.path_join(label + ".png"))

func _run() -> void:
    capture = "--capture" in OS.get_cmdline_user_args()
    if capture and DisplayServer.get_name() != "headless":
        DisplayServer.window_set_flag(DisplayServer.WINDOW_FLAG_NO_FOCUS, true)
    await _root_scene()
    await _story()
    await _town_recruiting()
    await _hero_and_companions()
    await _combat_item()
    await _route_planning()
    await _ridge_pass()
    await _passage_wins()
    await _branch_endings()
    await _defeat_ends()
    await _rival_raids()
    await _save_load()
    await _sites()
    print("Demo smoke: ", "PASS" if failures == 0 else "%d failures" % failures)
    quit(failures)

func _root_scene() -> void:
    var game: Node = load("res://scenes/game.tscn").instantiate()
    # The game plays a campaign; this one holds just the old demo map.
    var fixture: GDScript = load("res://tests/campaign_fixture.gd")
    game.campaign_path = fixture.write_old_passage("user://demo_smoke_campaign")
    game.save_dir = "user://demo_smoke_campaign"
    root.add_child(game)
    await process_frame
    var intro := _find_cutscene(game)
    check(intro != null and game.adventure == null, "A new game opens on the intro")
    if intro != null:
        await process_frame
        check(intro._slide == 0 and intro._line == 0 and intro._lines.get_child_count() == 2, "The first slide shows, its lines laid out in advance")
        intro.advance()
        check(intro._line == 1, "Click / Space shows the next line")
        intro.skip()
        await process_frame
    check(game.adventure == null and is_instance_valid(game._menu_layer), "The main menu follows the opening intro")
    var menu_buttons: Array = game._menu_layer.find_children("*", "Button", true, false)
    check(not menu_buttons.is_empty() and menu_buttons[0].text == "New expedition", "The main menu offers a new expedition")
    if not menu_buttons.is_empty(): menu_buttons[0].pressed.emit()
    await process_frame
    intro = _find_cutscene(game)
    check(intro != null and game.adventure == null, "Starting a new expedition opens the wolf cutscene")
    if intro != null:
        check(intro.slides.size() == 2 and not intro.show_title, "The wolf cutscene has two untitled story slides")
        intro.skip()
        await process_frame
    check(game.adventure != null and game.screens.base == game.adventure, "The wolf cutscene starts the adventure map")
    check(game.adventure.screens == game.screens, "Adventure pushes onto the root screen stack")
    check(game.adventure.notice.text.begins_with("Quest log updated:"), "Starting the map explicitly announces the updated wolf quest")
    game.queue_free()
    await process_frame

func _find_cutscene(game: Node) -> Control:
    for node in game.find_children("*", "Control", true, false):
        if node.has_method("skip") and node.has_signal("finished"):
            return node
    return null

func _scene(map_path: String, army: Array) -> Node2D:
    var scene: Node2D = load("res://scenes/desert.tscn").instantiate()
    scene.get_node("Map").map_path = map_path
    scene.passage_seed = 1
    root.add_child(scene)
    await process_frame
    scene.army = army.duplicate(true)
    return scene

func _auto_battle(scene: Node2D) -> String:
    var battle: Control = scene.battle
    battle.animation_speed = 0.02
    while battle.busy: await process_frame
    if battle._deploying():
        battle.give_orders()
        while battle.busy: await process_frame
    if battle._opening() > 0:
        # The player must explicitly use or skip Marshal before auto-battle.
        for unit in battle.state.units:
            if unit.player and int(unit.count) > 0:
                battle._toggle_order(unit.cell)
                break
        check(battle.give_orders(), "Marshal chooses a starter before auto-battle")
        while battle.busy: await process_frame
    battle.auto_button.button_pressed = true
    while battle.busy or battle.state.result == "ongoing": await process_frame
    var result: String = battle.state.result
    battle.return_button.pressed.emit()
    await process_frame
    # The result (and spoils) screens come first: Continue, as a player would.
    while scene.screens.top() != null and scene.screens.top().get_script() == load("res://scripts/battle_report.gd"):
        scene.screens.top().continue_button.pressed.emit()
        await process_frame
    return result

func _story() -> void:
    var scene := await _scene("res://content/maps/old_passage.json", WEEK2_ARMY)
    check(scene.state.quests.any(func(q): return q.id == "wolves"), "Level 1: clear the vale's wolves")
    check(not scene.state.quests.any(func(q): return q.main), "The main quest waits for Ushari")
    check(scene.state.specials.is_empty(), "No companion at the start")
    check(scene.state.lore.size() >= 1, "The first lore entry is in the codex")
    scene.toggle_quest_log()
    check(scene.quest_log.visible, "Q opens the quest log")
    scene.toggle_quest_log()
    scene.dialogue.skip_all()
    check(not scene.dialogue.is_speaking(), "Dialogue can be dismissed")
    var druid := Vector2i(-7, -5)
    check(scene.map_view.anchors.has(druid), "The hooded figure stands beside the Hermit's Wolves")
    for camp in [Vector2i(-8, -3), Vector2i(-10, -2), Vector2i(-7, -6)]:   # Hill, Den, Hermit's
        await _clear_camp(scene, camp)
        check(not scene._guarded(camp), "Wolf pack at %s is cleared" % camp)
    check("HOODED DRUID" in _heard or "Hooded Druid" in _heard, "The hooded figure warns the player before battle")
    check(not scene.map_view.anchors.has(druid), "The druid walks off once his wolves fall")
    check(scene.state.specials.is_empty(), "Ushari does not arrive at the final wolf kill")
    check(scene.state.story_choice.is_empty(), "No arrival conversation before nightfall")
    scene.dialogue.skip_all()
    # The old demo's next beats (the vale cleared is level 2 and a path, Ushari at
    # nightfall, leaving her in charge) need the wolves quest done, and that now
    # takes five packs, not these three: they are not played here. The path
    # screen itself is checked in _sites, on a map with no story.
    scene.queue_free()
    await process_frame
    # Offers: a tiny map where a camp sells a clue for gold.
    var path := _tiny_map("demo_offer", [{"id": "skeleton_warrior", "count": 3}], true)
    scene = await _scene(path, WEEK2_ARMY)
    check(scene.travel_to(Vector2i(0, 1)), "Walk to the scholar's camp")
    await _walk(scene)
    check(scene._offer_box.get_child_count() == 1, "The camp's offer appears in the sidebar")
    var gold := int(scene.state.treasury.Gold)
    check(scene.accept_offer("clue"), "Paying for a clue succeeds")
    check(int(scene.state.treasury.Gold) == gold - 100, "The clue costs its price")
    check(scene.dialogue.is_speaking(), "The clue is delivered as dialogue")
    scene.queue_free()
    await process_frame

## Hero (H): the paper doll helps the whole army; cursed items stay on.
## Companions (P): battle stats at their level.
func _hero_and_companions() -> void:
    var scene := await _scene("res://content/maps/old_passage.json", [{"id": "levy_spearman", "count": 24}])
    for id in ["greyfang_helm", "barrow_blade", "drowned_crown"]: scene._apply_state(JSON.parse_string(scene.adventure.add_item(id)))
    scene._apply_state(JSON.parse_string(scene.adventure.join_special("ushari")))   # she joins in level 1
    check(scene.open_hero(), "The hero screen opens")
    var sheet: Control = scene.screens.top()
    check(sheet._pack.get_child_count() == 3, "Three items wait in the backpack")
    check(sheet.put_on("greyfang_helm") and sheet.put_on("barrow_blade"), "The commander wears a helm and a blade")
    check(int(scene.state.army_bonus.defense) == 2 and int(scene.state.army_bonus.attack) == 2, "Worn items help every troop stack")
    check("+2 attack" in sheet._bonus.text, "The screen spells out the army-wide bonus")
    var gather: Button = sheet._map_actions.get_node("item_rally")
    check(not gather.disabled and "item_ward" in scene.state.army_bonus.item_powers, "Worn gear unlocks map and combat powers")
    gather.pressed.emit()
    check(scene.state.item_used_today and sheet._map_actions.get_node("item_ward").disabled, "One activation spends the map use for all gear")
    check(sheet.put_on("drowned_crown"), "The cursed crown goes on")
    check(not sheet.take_off("trinket1") and "cursed" in sheet._message.text, "The cursed crown will not come off")
    sheet._describe("drowned_crown")
    check("Cursed" in sheet._detail.get_parsed_text(), "The item details warn of the curse")
    if capture: await _capture("hero_screen")
    sheet.find_child("Done", true, false).pressed.emit()
    await process_frame
    check(scene.open_party(), "The companions screen opens")
    var party: Control = scene.screens.top()
    await process_frame
    var shown := false
    for label in party.find_children("*", "Label", true, false):
        if (label as Label).text.begins_with("In battle:"): shown = true
    check(shown, "Each companion card shows their battle stats")
    if capture: await _capture("companions_screen")
    party.find_child("Done", true, false).pressed.emit()
    await process_frame
    scene.queue_free()

func _town_recruiting() -> void:
    var scene := await _scene("res://content/maps/old_passage.json", [{"id": "woad_runner", "count": 24}])
    check(scene._town_button.visible, "Enter-town button shows in Varenhold")
    check(scene.open_town(), "The hero can enter Varenhold")
    var town: Control = scene.screens.top()
    check(town != null and town.has_method("recruit"), "Town screen is pushed")
    check(town._cards.get_child_count() == 5, "Varenhold offers the five Cruth tiers")
    check(town.tab == "hall" and town._pages["hall"].visible, "Varenhold opens on its Great Hall")
    check(not town._home_report.text.is_empty(), "The household reports the current search")
    town.show_tab("recruit")
    var gold := int(scene.state.treasury.Gold)
    check(town.recruit("woad_runner", 6), "Recruiting levies succeeds")
    check(int(scene.state.treasury.Gold) == gold - 270, "Recruiting spends 45 gold per runner")
    check(scene.army.any(func(s): return s.id == "woad_runner" and s.count == 30), "Recruits merge into the existing stack")
    check(not town.recruit("teulu", 3), "Cannot afford three of the Teulu")
    check(not town.recruit("woad_runner", 999), "Cannot recruit past the weekly pool")
    # Buildings: tiers 3-5 wait for their dwellings; one building a day.
    var warriors: Control = town._cards.get_node("painted_blade")
    check(warriors.find_child("Recruit", true, false).disabled and "Blade Circle" in warriors.find_child("Recruit", true, false).text, "Painted Blades wait for the Blade Circle")
    town.show_tab("build")
    check(town._pages["build"].visible, "The Build tab opens")
    check(town._buildings.get_node("knights_hall").find_child("Build", true, false) == null, "The Knights' Hall is locked behind its requirements")
    if capture: await _capture("town_build")
    check(town.build("armoury"), "The Blade Circle is built")
    check("armoury" in town._town().buildings and town._town().built_today, "The town records today's building")
    check(not town.build("marketplace"), "A second building must wait for tomorrow")
    town.show_tab("recruit")
    check(not town._cards.get_node("painted_blade").find_child("Recruit", true, false).disabled, "Painted Blades can now be recruited")
    town.show_tab("market")
    check("→" in town._quote.text, "Hallowmere's Marketplace lets Varenhold trade too (quote shown)")
    town.find_child("Leave", true, false).pressed.emit()
    await process_frame
    check(scene.open_garrison(), "The hero can garrison Varenhold")
    var garrison: Control = scene.screens.top()
    check(garrison.move("woad_runner", 10, true), "Ten levies stay behind as a garrison")
    check(scene.army.any(func(s): return s.id == "woad_runner" and s.count == 20), "The garrisoned levies leave the army")
    check(not garrison.move("woad_runner", 20, true), "The hero cannot leave without an army")
    check(garrison.move("woad_runner", 5, false), "Troops can rejoin from the garrison")
    garrison.find_child("Done", true, false).pressed.emit()
    await process_frame
    check(scene.screens.depth() == 0 and scene.get_node("HUD").visible, "Leaving the town returns to the map")
    scene.queue_free()
    await process_frame

## HoMM3 routes: a first click only plans; a second click sets off; Esc cancels.
func _route_planning() -> void:
    var scene := await _scene("res://content/maps/old_passage.json", WEEK2_ARMY)
    scene.dialogue.skip_all()
    var start: Vector2i = scene.hero.cell
    var goal := Vector2i(-7, 2)
    check(scene.click_cell(goal), "A first click plans a route")
    await process_frame
    check(scene.hero.cell == start and not scene.hero.moving, "Planning does not move the hero")
    check(not scene.overlay.path.is_empty() and scene.overlay.path[-1] == goal, "The planned route is drawn")
    scene._inspect(Vector2i(-10, 4))                          # looking elsewhere...
    check(scene.overlay.path[-1] == goal, "...keeps the planned route on the map")
    scene.cancel_route()
    check(scene._planned == scene.NO_CELL, "Esc / right-click cancels the plan")
    check(scene.click_cell(goal) and scene.click_cell(goal), "Clicking the planned hex again sets off")
    await _walk(scene)
    check(scene.hero.cell != start, "The hero travelled")
    check(scene.hero.cell != goal or scene._planned == scene.NO_CELL, "Arriving clears the plan")
    scene.queue_free()
    await process_frame

func _ridge_pass() -> void:
    var scene := await _scene("res://content/maps/old_passage.json", WEEK2_ARMY)
    check(scene._guarded(RIDGE_GUARD), "The Coldwater bridge starts guarded")
    check(scene._xp_at(RIDGE_GUARD) > 0, "The bridge guards show what victory is worth")
    scene.dialogue.skip_all()
    check(scene.travel_to(Vector2i(-7, 2)), "March down the road toward the Coldwater")
    await _walk(scene)
    check(scene.travel_to(RIDGE_GUARD), "Player can order an attack on the bridge guards")
    await _walk(scene)
    check(is_instance_valid(scene.battle), "Reaching the guards starts a battle")
    check(scene.screens.depth() == 1, "Battle is pushed on the screen stack")
    check(scene.battle.heading.text == "BRIDGE WARDENS", "Battle is titled after the guards")
    check(not scene.get_node("HUD").visible, "Adventure HUD is hidden under the battle")
    var result := await _auto_battle(scene)
    check(result == "victory", "A week-two army beats the bridge guards")
    check(scene.screens.depth() == 0 and scene.get_node("HUD").visible, "Battle pops back to the adventure")
    check(not scene._guarded(RIDGE_GUARD), "Beaten guards no longer hold the pass")
    check(scene.hero.cell == RIDGE_GUARD, "Hero steps into the pass after victory")
    check(not scene.map_view.anchors[RIDGE_GUARD].visible, "Guard camp disappears from the map")
    check(int(scene.state.treasury.Gold) >= 2750, "Guard reward gold is paid")
    check(scene.loot().any(func(item): return item.id == "wolfpelt_boots"), "Guard item drop joins the carried items")
    scene.queue_free()
    await process_frame

## A two-hex map: the only old mine must hide the passage.
func _tiny_map(name: String, mine_guards: Array, with_camp := false) -> String:
    var tiles := []
    for q in range(-2, 3):
        for r in range(-2, 3):
            if absi(q + r) <= 2:
                tiles.append({"q": q, "r": r, "terrain": "sand", "passable": true, "moveCost": 1.0, "variant": 0})
    var map := {"version": 1, "name": "Test", "radius": 2, "tiles": tiles, "objects": [
        {"q": -1, "r": 0, "type": "town", "name": "Camp", "factionId": 1},
        {"q": 1, "r": 0, "type": "old_mine", "name": "Last Mine"}]}
    if with_camp:
        map.objects.append({"q": 0, "r": 1, "type": "quest_giver", "name": "Camp of Scholars"})
        map.objects.append({"q": 1, "r": -2, "type": "old_mine", "name": "Other Mine"})
        FileAccess.open("user://%s.triggers.json" % name, FileAccess.WRITE).store_string(JSON.stringify({
            "offers": [{"id": "clue", "label": "Buy a clue (100 gold)", "at": "Camp of Scholars", "cost": {"Gold": 100}, "then": [{"clue": true}]}],
            "triggers": [{"id": "meet", "when": {"event": "visit", "name": "Camp of Scholars"}, "do": [{"offer": "clue"}]}]}))
    var path := "user://%s.json" % name
    FileAccess.open(path, FileAccess.WRITE).store_string(JSON.stringify(map))
    FileAccess.open("user://%s.encounters.json" % name, FileAccess.WRITE).store_string(
        JSON.stringify({"objects": {"Last Mine": {"guards": mine_guards}}}))
    return path

func _passage_wins() -> void:
    var scene := await _scene(_tiny_map("demo_win", [{"id": "skeleton_warrior", "count": 3}]), WEEK2_ARMY)
    check(scene.travel_to(Vector2i(1, 0)), "Player attacks the last old mine")
    await _walk(scene)
    check(is_instance_valid(scene.battle), "The old mine is guarded")
    check(await _auto_battle(scene) == "victory", "The mine guards fall")
    check(scene.state.won, "Clearing the passage mine wins the scenario")
    var top: Control = scene.screens.top()
    check(top != null and top.victory, "Victory screen is shown")
    top.find_child("NewExpedition", true, false).pressed.emit()
    await process_frame
    check(scene.screens.depth() == 0 and not scene.state.won and scene.state.day == 1, "New expedition restarts the scenario")
    check(scene._guarded(Vector2i(1, 0)), "Restart restores the guards")
    scene.queue_free()
    await process_frame

## Use the production choice and ending scripts on a short combat map.
func _branch_endings() -> void:
    var production: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("res://content/maps/old_passage.triggers.json"))
    for branch in ["return_to_father", "follow_ushari"]:
        var path := _tiny_map("demo_branch_" + branch, [{"id": "skeleton_warrior", "count": 3}])
        var map: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(path))
        map.objects[0].name = "Varenhold"
        FileAccess.open(path, FileAccess.WRITE).store_string(JSON.stringify(map))
        var script: Dictionary = production.duplicate(true)
        script.erase("survey_site")
        script.erase("rival_lord")
        script.triggers = [
            {"id": "southern_route", "when": {"event": "start"}, "do": []},
            {"id": "aldren_camp", "when": {"event": "start"}, "do": [
                {"lore": ["Gate rune · Esh Varen", "home"]},
                {"lore": ["Gate rune · Tal Eren", "bridge"]},
                {"lore": ["Gate rune · Orun", "assembly"]}]},
            {"id": "hallowmere", "when": {"event": "start"}, "do": [{"join": "ushari"}, {"quest": "aldren"}]},
            production.triggers.filter(func(t): return t.id == "passage")[0]]
        FileAccess.open(path.get_basename() + ".triggers.json", FileAccess.WRITE).store_string(JSON.stringify(_whole(script)))
        var scene := await _scene(path, WEEK2_ARMY)
        scene.dialogue.skip_all()
        scene.travel_to(Vector2i(1, 0))
        await _walk(scene)
        check(await _auto_battle(scene) == "victory", "The search reaches the entrance")
        check(not scene.state.won, "Finding the survey awaits a choice")
        scene.dialogue.skip_all()
        await process_frame
        await process_frame
        var gate: Control = scene.screens.top()
        check(gate != null and gate.has_method("try_lock"), "The survey puzzle precedes the ending choice")
        if gate == null or not gate.has_method("try_lock"):
            scene.queue_free()
            continue
        gate.leave_gate()
        await process_frame
        check(scene.screens.depth() == 0 and not scene.state.won, "Leaving the gate returns to exploration")
        scene.end_day()
        await _turn_done(scene)
        check(scene.screens.depth() == 0, "The dismissed gate stays closed during exploration")
        check(scene.save_game() and scene.load_game(), "An unresolved gate survives save/load")
        scene.dialogue.skip_all()
        await process_frame
        await process_frame
        gate = scene.screens.top()
        check(gate != null and gate.has_method("try_lock"), "Loading at the gate restores its puzzle")
        if gate == null or not gate.has_method("try_lock"):
            scene.queue_free()
            continue
        check(not gate.try_lock(), "Wrong runes leave the gate locked")
        gate.ask_ushari()
        check(gate.hints == 1, "Ushari helps read the gate")
        for wheel in range(4):
            while gate.wheels[wheel] != wheel: gate.turn_wheel(wheel)
        check(gate.try_lock(), "Correct runes open the gate")
        scene.dialogue.skip_all()
        await process_frame
        await process_frame
        var choice: Control = scene.screens.top()
        check(choice != null and choice.get("choice") != null, "The branch choice is shown")
        if choice == null: scene.queue_free(); continue
        if capture: await _capture("story_choice")
        var night: int = scene.state.day
        choice.select(branch)
        await process_frame
        var film: Control = scene.screens.top()
        check(film != null and film.get("outcome") != null, "The selected night scene plays")
        check(scene.state.won and scene.state.story_outcome.night == night, "Both routes commit on the decision night")
        check(scene.state.story_outcome.route == "greyfen_road" and not scene.state.story_outcome.passage_entered, "Both endings lead to the next surface journey")
        check(scene.state.story_outcome.aldren_trace == "annotated_survey", "Aldren's presence is confirmed in the chapter handoff")
        check(scene.state.specials.size() == 1, "Ushari stays with the expedition on both routes")
        if film != null:
            film.advance()
            film.advance()
            if capture: await _capture("story_" + branch)
            for i in 8:
                if film._closed: break
                film.advance()
        await process_frame
        check(scene.screens.top() != null and scene.screens.top().get("victory") == true, "The night scene leads to the chapter result")
        check(not JSON.parse_string(scene.adventure.choose_story(branch)).ok, "A committed choice cannot be taken twice")
        scene.queue_free()
        await process_frame

## Godot's JSON reader turns every number into a float and its writer keeps the
## ".0"; the engine's scenario check wants whole numbers written whole.
func _whole(value: Variant) -> Variant:
    if value is float and value == floorf(value): return int(value)
    if value is Array: return value.map(_whole)
    if value is Dictionary:
        var out := {}
        for key in value: out[key] = _whole(value[key])
        return out
    return value

func _defeat_ends() -> void:
    var scene := await _scene(_tiny_map("demo_loss", [{"id": "ancient_guardian", "count": 3}]),
        [{"id": "levy_spearman", "count": 2}])
    scene.travel_to(Vector2i(1, 0))
    await _walk(scene)
    check(await _auto_battle(scene) == "defeat", "A token army loses")
    var top: Control = scene.screens.top()
    check(top != null and not top.victory, "Defeat screen is shown when the army falls")
    check(scene._guarded(Vector2i(1, 0)), "Guards still hold the mine after a defeat")
    scene.queue_free()
    await process_frame

func _turn_done(scene: Node2D) -> void:
    await process_frame
    while scene.turn_busy: await process_frame
    await process_frame
    if scene.state.get("encounter") != null and scene.dialogue.is_speaking():   # an ambush waits for its line
        scene.dialogue.skip_all()
        await process_frame

## Tiny map with a Shariw town: the war-band rides out, steals a mine, and
## its visible moves animate; a weak hero gets ambushed on screen.
func _rival_raids() -> void:
    var tiles := []
    for q in range(-5, 6):
        for r in range(-5, 6):
            if absi(q + r) <= 5:
                tiles.append({"q": q, "r": r, "terrain": "sand", "passable": true, "moveCost": 1.0, "variant": 0})
    var map := {"version": 1, "name": "Raid", "radius": 5, "tiles": tiles, "objects": [
        {"q": -4, "r": 0, "type": "town", "name": "Camp", "factionId": 1},
        {"q": 0, "r": 0, "type": "gold_mine", "name": "Border Mine", "factionId": 1},
        {"q": 4, "r": 0, "type": "town", "name": "Ain Sharu", "factionId": 2}]}
    FileAccess.open("user://demo_raid.json", FileAccess.WRITE).store_string(JSON.stringify(map))
    var scene := await _scene("user://demo_raid.json", [{"id": "levy_spearman", "count": 1}])
    scene.dialogue.skip_all()
    var stolen := false
    for day in 4:
        scene.end_day()
        await _turn_done(scene)
        if is_instance_valid(scene.battle): break
        stolen = stolen or scene.state.owners.any(func(o): return o[0] == 0 and o[1] == 0 and o[2] == 2)
    check(stolen or is_instance_valid(scene.battle), "The war-band raids the border mine or attacks")
    for i in 4:
        if is_instance_valid(scene.battle): break
        scene.end_day()
        await _turn_done(scene)
    check(is_instance_valid(scene.battle), "A strong war-band ambushes a one-levy army")
    if is_instance_valid(scene.battle):
        check(await _auto_battle(scene) == "defeat", "The ambush is lost")
        var top: Control = scene.screens.top()
        check(top != null and not top.victory, "Losing the army to an ambush ends the expedition")
    scene.queue_free()
    await process_frame

func _save_load() -> void:
    var scene := await _scene("res://content/maps/old_passage.json", WEEK2_ARMY)
    scene.dialogue.skip_all()
    scene.travel_to(Vector2i(-8, 4))
    await _walk(scene)
    scene.end_day()
    await _turn_done(scene)
    var day: int = scene.state.day
    var cell: Vector2i = scene.hero.cell
    var gold: int = scene.state.treasury.Gold
    check(scene.save_game(), "Quicksave succeeds")
    scene.end_day()
    await _turn_done(scene)
    scene.travel_to(Vector2i(-10, 5))
    await _walk(scene)
    check(scene.load_game(), "Quickload succeeds")
    check(scene.state.day == day and scene.hero.cell == cell and int(scene.state.treasury.Gold) == gold, "Load restores day, hero and treasury")
    check(scene.army.size() == WEEK2_ARMY.size(), "Load restores the army")
    scene.queue_free()
    await process_frame

## Northern sites: a chest holds gold (no experience off the battlefield), a
## war journal teaches, an obelisk rules out a false mine, and a dwelling opens
## a one-creature recruit screen.
func _sites() -> void:
    var tiles := []
    for q in range(-3, 4):
        for r in range(-3, 4):
            if absi(q + r) <= 3:
                tiles.append({"q": q, "r": r, "terrain": "grass", "passable": true, "moveCost": 1.0, "variant": 0})
    var map := {"version": 1, "name": "Sites", "radius": 3, "ground": "grass", "tiles": tiles, "objects": [
        {"q": -3, "r": 0, "type": "town", "name": "Camp", "factionId": 1},
        {"q": -2, "r": 0, "type": "pickup", "name": "Strongbox", "kind": "chest"},
        {"q": -1, "r": 0, "type": "pickup", "name": "Field Book", "kind": "tome"},
        {"q": -1, "r": 2, "type": "dwelling", "name": "Wolf Den", "kind": "grey_wolf"},
        {"q": 0, "r": -2, "type": "obelisk", "name": "Stone"},
        {"q": 3, "r": -3, "type": "old_mine", "name": "Mine A"},
        {"q": 3, "r": 0, "type": "old_mine", "name": "Mine B"}]}
    FileAccess.open("user://demo_sites.json", FileAccess.WRITE).store_string(JSON.stringify(map))
    var scene := await _scene("user://demo_sites.json", WEEK2_ARMY)
    var gold := int(scene.state.treasury.Gold)
    var hero_xp := int(scene.state.hero_progress.xp)
    check(scene.travel_to(Vector2i(-2, 0)), "Walk to the chest")
    await _walk(scene)
    check(not is_instance_valid(scene._chest_panel), "A chest asks nothing: it holds gold")
    check(int(scene.state.treasury.Gold) == gold + 1000, "The chest's gold is taken")
    check(int(scene.state.hero_progress.xp) == hero_xp, "A chest gives no experience")
    check(not scene.map_view.anchors[Vector2i(-2, 0)].visible, "The opened chest leaves the map")
    check(scene._xp_bar.visible and scene._xp_title.text.contains("Level 1"), "The XP bar shows the commander's level")
    var xp: int = scene.state.specials[0].xp
    check(scene.travel_to(Vector2i(-1, 0)), "Walk to the war journal")
    while scene.hero.moving and not is_instance_valid(scene.popup): await process_frame
    await _walk(scene)
    await process_frame
    # Level 2: the pop-up's "Choose a path" (pressed by _walk) opens the path screen.
    check(bool(scene.state.tree.needs_path), "Level 2 asks for a path")
    var tree: Control = scene.screens.top()
    check(tree != null and tree.has_method("choose"), "The path screen opens from the level-up pop-up")
    if tree != null and tree.has_method("choose"):
        check(tree._columns.get_child_count() == 3, "Three readable path tabs are shown")
        check(not tree.choose("veined"), "The Veined is not chosen at level 2")
    while scene.screens.depth() > 0:                     # decide later
        scene.screens.top().finished.emit({})
        await process_frame
    check(int(scene.state.hero_progress.xp) == hero_xp + 150, "The journal teaches the commander")
    check(int(scene.state.specials[0].xp) == xp + 150, "... and the companions")
    check(int(scene.state.hero_progress.level) == 2, "150 XP is level 2")
    check(scene._xp_title.text.contains("choose your path"), "An unchosen path is shown on the XP bar")
    check(scene.open_tree(), "The path screen opens again from the map")
    tree = scene.screens.top()
    if tree != null and tree.has_method("choose"):
        check(tree.choose("marshal"), "The Marshal's path can be chosen")
        check(int(scene.state.tactics_rank) == 1, "First Orders comes with the Marshal's path")
        check(not scene.state.tree.needs_path, "The path is chosen for good")
        tree.find_child("Done", true, false).pressed.emit()
        await process_frame
    check(scene.travel_to(Vector2i(0, -2)), "Walk to the obelisk")
    while scene.hero.moving and not is_instance_valid(scene.popup): await process_frame
    # HoMM3 pop-up: the walk waits on it; the map ignores clicks until OK.
    check(is_instance_valid(scene.popup) and scene.popup.title == "Stone", "Visiting the obelisk opens its pop-up")
    check(scene.popup.reward.contains("leads nowhere"), "The pop-up says what the obelisk revealed")
    check(not scene.travel_to(Vector2i(-3, 0)), "The map waits while the pop-up is open")
    if capture: await _capture("map_popup")
    scene.popup.choose(0)
    await _walk(scene)
    check(scene.state.ruled_out.size() == 1, "The obelisk rules out a false mine")
    check(scene.notice.text.contains("leads nowhere"), "The obelisk's reading is shown")
    scene.end_day()
    await _turn_done(scene)
    check(scene.travel_to(Vector2i(-1, 2)), "Walk to the wolf den")
    await _walk(scene)
    await process_frame
    var top: Control = scene.screens.top()
    check(top != null and top.has_method("recruit"), "An owned dwelling opens its recruit screen")
    if top != null and top.has_method("recruit"):
        check(top._cards.get_child_count() == 1, "The den offers only its wolves")
        check(top.recruit("grey_wolf", 2), "Wolves can be recruited")
        top.find_child("Leave", true, false).pressed.emit()
        await process_frame
    scene.queue_free()
    await process_frame

func _combat_item() -> void:
    var scene := await _scene("res://content/maps/old_passage.json", [{"id":"woad_runner", "count":12}])
    for id in ["wolfpelt_boots", "barrow_blade"]:
        scene._apply_state(JSON.parse_string(scene.adventure.add_item(id)))
        check(scene.equip(id).ok, "The commander equips " + id)
    check(scene.use_item("wolfpelt_boots").ok, "Use March on the map")
    scene.army = [{"id":"woad_runner", "count":12}]
    var encounter := {"guards":[{"id":"giant_guard","count":1}], "seed":1}
    check(scene.start_battle(encounter, "Equipment", func(_result): pass), "Enter battle with gear")
    var battle: Control = scene.battle
    battle.animation_speed = 0.02
    while battle.busy: await process_frame
    battle.give_orders()
    while battle.busy: await process_frame
    var active: String = battle.state.active
    var attack := int(battle.units[active].attack)
    check(battle.press_ability("item_rally"), "Map use leaves the battle activation available")
    while battle.busy: await process_frame
    check(battle.state.active == active and int(battle.units[active].attack) == attack + 4, "Rally buffs the acting troop without ending its turn")
    check(not battle.press_ability("item_march"), "The army cannot use a second item")
    scene.queue_free()
    await process_frame
