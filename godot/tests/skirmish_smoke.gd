extends SceneTree
## Battle skirmish, as a player meets it: main menu -> setup -> buy two armies
## (troops and class characters, through the builder's own controls) -> deploy ->
## an ability through its button -> auto-battle to the end -> the result screen
## -> rematch / swap -> a hotseat battle (two deployments, orders by side) ->
## statuses, pushes, pulls and obstacles through the ability buttons.
## Names and texts of abilities, classes and fields are read from the catalogue
## and the battle state, never spelled out here: the data may reword them.
## Gold is never spelled out either: the purse is picked from the catalogue's
## budgets by the engine's own prices, and troop counts are sized from what the
## engine says is left. What an ability should do (how far, which status, how
## many obstacles) is read from the staged abilities.json. Only ids are fixed.
## Run with --headless --script res://tests/skirmish_smoke.gd
## (screenshots for the user come from tests/skirmish_capture.gd)

var failures := 0
var game: Node
var screen: Control

func _initialize() -> void:
    create_timer(240).timeout.connect(func(): push_error("Skirmish smoke timed out"); quit(1))
    _run.call_deferred()

func check(condition: bool, message: String) -> void:
    if not condition:
        failures += 1
        push_error("FAIL: " + message)

func _click(control: Control, local: Vector2) -> void:
    var event := InputEventMouseButton.new()
    event.pressed = true
    event.button_index = MOUSE_BUTTON_LEFT
    event.position = control.get_global_transform_with_canvas() * local
    root.push_input(event, true)
    event = event.duplicate()
    event.pressed = false
    root.push_input(event, true)

## Chooses the item whose metadata matches, as a click on the dropdown would.
func _pick(option: OptionButton, wanted: Variant) -> bool:
    for item in option.item_count:
        if option.get_item_metadata(item) == wanted:
            option.select(item)
            option.item_selected.emit(item)
            return true
    return false

func _row(slot: int) -> Node:
    return screen.rows_box.get_node("Slot%d" % slot)

## Puts a troop stack or a class character in a slot through the row's controls.
func _fill(slot: int, pick: Dictionary, amount: int) -> void:
    check(_pick(_row(slot).get_node("Line/Kind"), pick), "Slot %d offers %s" % [slot, str(pick)])
    await process_frame
    await process_frame
    var spin: SpinBox = _row(slot).get_node_or_null("Line/Count" if pick.has("id") else "Line/Level")
    check(spin != null, "Slot %d shows a %s stepper" % [slot, "count" if pick.has("id") else "level"])
    if spin != null and amount != int(spin.value): spin.value = amount
    await process_frame
    await process_frame

const Board = preload("res://scripts/combat_board.gd")

## The option of `class_id`'s tree that brings ability `ability_id` (its id), from the catalogue.
func _branch_for(class_id: String, ability_id: String) -> String:
    for faction in screen_catalog.get("factions", []):
        for definition in faction.get("classes", []):
            if str(definition.id) != class_id: continue
            for node in definition.get("tree", []):
                for option in node.get("choice", []):
                    for ability in option.get("abilities", []):
                        if str(ability.id) == ability_id: return str(option.id)
    check(false, "The catalogue has a path of %s that brings %s" % [class_id, ability_id])
    return ""

var screen_catalog: Dictionary = {}

## A stack's chips are its own: children of its figure, inside its own hex, and
## on no other stack's hex.
func _check_chips(battle: Control, label: String) -> int:
    var seen := 0
    var board: Control = battle.board
    for unit in battle.state.units:
        if int(unit.count) <= 0 or unit.get("hidden", false): continue
        var expected: Array = board.effect_chips(unit).map(func(chip): return chip.code)
        check(board.chip_texts(unit.key) == expected, "%s: %s shows the chips of its own effects (%s, got %s)" % [label, unit.name, str(expected), str(board.chip_texts(unit.key))])
        var row: Node = board.actors[unit.key].get_node("Effects")
        check(row.get_parent() == board.actors[unit.key], "%s: %s's chips are part of its own figure" % [label, unit.name])
        if expected.is_empty():
            check(row.get_child_count() == 0, "%s: %s has no chip without an effect" % [label, unit.name])
            continue
        seen += 1
        check(row.get_child_count() <= board.MAX_CHIPS, "%s: at most %d chips on a stack" % [label, board.MAX_CHIPS])
        var rect: Rect2 = board.chip_rect(unit.key)
        var centre: Vector2 = board.cell_point(unit.cell)
        var hex := Rect2(centre - board.HEX / 2.0, board.HEX)
        check(hex.grow(1.0).encloses(rect), "%s: %s's chips lie inside its own hex (%s in %s)" % [label, unit.name, str(rect), str(hex)])
        check(Geometry2D.is_point_in_polygon(rect.get_center(), board.hex_points(centre)), "%s: %s's chips are centred on its own hex" % [label, unit.name])
        for other in battle.state.units:
            if other.key == unit.key or int(other.count) <= 0: continue
            var theirs: PackedVector2Array = board.hex_points(board.cell_point(other.cell))
            for corner in [rect.position, rect.end, Vector2(rect.end.x, rect.position.y), Vector2(rect.position.x, rect.end.y), rect.get_center()]:
                check(not Geometry2D.is_point_in_polygon(corner, theirs), "%s: %s's chips do not reach onto %s's hex" % [label, unit.name, other.name])
        for chip in row.get_children():
            check(chip.get_child(0).get_theme_font_size("font_size") * row.scale.x >= 13.0, "%s: chip letters are at least 13 px on the board" % label)
    return seen

func _engine_check(army: Array) -> Dictionary:
    return JSON.parse_string(screen.bridge.skirmish_check(ProjectSettings.globalize_path(screen.data_dir), JSON.stringify(army), screen.budget))

## The engine's price for `army` (it prices an army whether or not it is legal).
func _price(army: Array) -> int:
    return int(JSON.parse_string(screen.bridge.skirmish_check(ProjectSettings.globalize_path(screen.data_dir), JSON.stringify(army), 0)).get("cost", -1))

## The smallest of the catalogue's budgets that pays for every army in `armies`, or 0.
func _budget_for(armies: Array) -> int:
    var need := 0
    for army in armies:
        var price := _price(army)
        check(price > 0, "The engine prices %s (got %d)" % [JSON.stringify(army), price])
        need = maxi(need, price)
    var purses: Array = screen.catalog.budgets.map(func(value): return int(value))
    purses.sort()
    for purse in purses:
        if purse >= need: return purse
    check(false, "One of the catalogue's budgets %s pays for the test armies (%d gold)" % [str(purses), need])
    return 0

## Puts troop `id` in `slot` and buys as many as `share` of the gold the engine
## says is left pays for (at least one). Returns the count bought.
func _afford(slot: int, id: String, share: float) -> int:
    await _fill(slot, {"id": id}, 1)
    var left := int(_engine_check(screen.army_json(screen.armies[screen.building])).left)
    var each := _price([{"id": id, "count": 1}])
    check(left >= 0 and each > 0, "There is gold for at least one %s (%d left, %d each)" % [id, left, each])
    var count := 1 + maxi(0, int(floor(left * share / maxf(each, 1.0))))
    var spin: SpinBox = _row(slot).get_node("Line/Count")
    count = mini(count, int(spin.max_value))
    spin.value = count
    await process_frame
    await process_frame
    return count

## abilities.json as staged for the client, by id: what each ability is meant to do.
var ability_data: Dictionary = {}

## What ability `id` does at `level`, from the data: hexes pulled / pushed, the
## status it leaves on its one target (mods and rounds), obstacles placed, whether it clears one.
func _expected(id: String, level: int) -> Dictionary:
    var out := {"pull": 0, "push": 0, "slide": 0, "status": {}, "rounds": 0, "place": 0, "clear": false,
        "conditions": [], "mark": false, "step_in": false, "attack": str(ability_data.get(id, {}).get("attack", ""))}
    for effect in ability_data.get(id, {}).get("effects", []):
        if int(effect.get("min_level", 1)) > level: continue
        match str(effect.type):
            "pull": out.pull += int(effect.distance)
            "push": out.push += int(effect.distance)
            "slide": out.slide += int(effect.distance)
            "step_in": out.step_in = true
            "mark": out.mark = true
            "condition":
                if not effect.has("radius") and not str(effect.condition) in out.conditions: out.conditions.append(str(effect.condition))
            "place_obstacle": out.place += int(effect.get("length", 1))
            "clear_obstacle": out.clear = true
            "status":
                if effect.has("radius"): continue   # an area status: not on the one stack aimed at
                out.rounds = maxi(out.rounds, int(effect.get("rounds", 0)))
                for field in ["attack", "defense", "speed", "move", "damage_pct"]:
                    out.status[field] = int(out.status.get(field, 0)) + int(effect.get(field, 0))
    return out

func _settled(battle: Control) -> void:
    while is_instance_valid(battle) and battle.busy: await process_frame
    if is_instance_valid(battle):
        _check_log(battle)
        _check_lines(battle, "after an action")

## The first long clause (6 words or more) that `text` says twice, compared as
## plain words with bracketed notes left out; "" when it says nothing twice.
func _said_twice(text: String, marks: Array = [". ", ": ", "; ", " — ", " · "]) -> String:
    var brackets := RegEx.create_from_string("\\([^)]*\\)")
    var other := RegEx.create_from_string("[^a-z0-9+%-]+")
    var seen := {}
    var cut := brackets.sub(text, " ", true)
    for mark in marks: cut = cut.replace(mark, "\n")
    for clause in cut.split("\n", false):
        var words := other.sub(clause.to_lower(), " ", true).strip_edges()
        if words.split(" ", false).size() < 6: continue
        if seen.has(words): return words
        seen[words] = true
    return ""

## Every class of the faction being bought, put in `slot` at level 2 the way a
## player would: the details panel and the two path buttons say each path once
## (its name, its description, every ability it grants by name) and no sentence twice.
func _check_path_text(slot: int) -> void:
    var paths := 0
    for definition in screen._faction(screen.factions[screen.building]).classes:
        await _fill(slot, {"class": str(definition.id)}, 2)
        var shown: String = screen.detail.get_parsed_text()
        check(str(definition.name) in shown, "The details panel shows the class in the slot last touched (%s)" % str(definition.name))
        # Inside one path (its description and what it grants) no clause twice. Two different
        # abilities may share a sentence of the data ("A tree blocks the way…"): each is whole.
        for line in shown.split("\n", false):
            if line.strip_edges().begins_with("•"): check(_said_twice(line.replace(" → ", "\n")).is_empty(), "%s: a path says nothing twice: '%s' in '%s'" % [str(definition.name), _said_twice(line.replace(" → ", "\n")), line])
        check(screen.detail.get_content_height() <= screen.detail.size.y, "%s's details fit their panel without scrolling (%d of %d px)" % [str(definition.name), screen.detail.get_content_height(), int(screen.detail.size.y)])
        for node in definition.tree:
            if int(node.level) > 2: continue
            for option in node.get("choice", []):
                paths += 1
                check(shown.count(str(option.description)) == 1, "%s's path %s is described once in the details" % [str(definition.name), str(option.name)])
                var button: Button = _row(slot).find_child("Option_" + str(option.id), true, false)
                check(button != null, "%s's path %s has its button under the slot" % [str(definition.name), str(option.name)])
                if button == null: continue
                check(button.text.count(str(option.description)) == 1 and _said_twice(button.text).is_empty(), "The %s button describes the path once" % str(option.name))
                check(button.tooltip_text.count(str(option.description)) == 1 and _said_twice(button.tooltip_text).is_empty(), "The %s tooltip says nothing twice: '%s'" % [str(option.name), _said_twice(button.tooltip_text)])
                var tip: Control = button._make_custom_tooltip(button.tooltip_text)
                var long_line: bool = Array(button.tooltip_text.split("\n")).any(func(line: String): return line.length() > 60)
                check((tip == null and not long_line) or (tip != null and tip.get_combined_minimum_size().x <= 460.0 and tip.text == button.tooltip_text), "The %s tooltip wraps inside a box narrower than the window" % str(option.name))
                if tip != null: tip.free()
                for ability in option.get("abilities", []):
                    check("%s (" % str(ability.name) in shown and "%s (" % str(ability.name) in button.tooltip_text, "%s still names the ability it grants, %s, in the details and the tooltip" % [str(option.name), str(ability.name)])
    check(paths >= 2, "The classes offer paths to check (%d)" % paths)
    check(_pick(_row(slot).get_node("Line/Kind"), {}), "The slot can be emptied again")
    await process_frame
    await process_frame

## The lines around the field show all of their text: the status line under it
## and the warning over it fit their own controls, and the status line stays in its strip.
func _check_lines(battle: Control, when: String) -> void:
    var status: RichTextLabel = battle.status
    check(status.get_content_height() <= status.size.y and status.position.y >= 622.0 and status.position.y + status.get_content_height() <= 662.0,
        "The status line shows all of its text %s (%d of %d px): '%s'" % [when, status.get_content_height(), int(status.size.y), status.get_parsed_text()])
    var text := status.get_parsed_text().strip_edges()
    check(text.is_empty() or text[-1] in ".…:)" or " · " in text or text.length() < 80, "The status line does not stop mid-sentence %s: '%s'" % [when, text])
    var warning: RichTextLabel = battle.warning
    check(warning.get_parsed_text().is_empty() or warning.get_content_height() <= warning.size.y, "The warning over the field shows all of its text %s (%d of %d px): '%s'" % [when, warning.get_content_height(), int(warning.size.y), warning.get_parsed_text()])
    check(_said_twice(battle.inspection.get_parsed_text(), [". "]).is_empty(), "The unit panel says no sentence twice %s: '%s'" % [when, _said_twice(battle.inspection.get_parsed_text(), [". "])])

var _character_blows := 0

## A special character is one figure with a health number: the log never counts
## it ("1 slain", "(1 left)"), and the health it reports is the engine's.
func _check_log(battle: Control) -> void:
    var lines: Array = battle.history   # the whole log each time: it drops its oldest lines as it grows
    var struck := RegEx.create_from_string("\\(level \\d+\\)(?: PINNED[^:]*| through[^:]*| \\([^)]*\\)[^:]*)?(?::| takes) \\d+ damage(.*)$")
    var hurt := RegEx.create_from_string("— (.+) is down to (\\d+) health")
    var last := {}
    for line in lines:
        var hit := struck.search(line)
        if hit != null:
            _character_blows += 1
            check("slain" not in hit.get_string(1) and "left)" not in hit.get_string(1) and "stack destroyed" not in hit.get_string(1), "The log words a blow on a special character for one figure: '%s'" % line)
            check("falls" in hit.get_string(1) or "health" in hit.get_string(1) or "still stands" in hit.get_string(1), "…and says what became of it: '%s'" % line)
        var mark := hurt.search(line)
        if mark != null: last[mark.get_string(1)] = int(mark.get_string(2))
        for fallen in last.keys():
            if "— %s falls" % fallen in line: last.erase(fallen)
    if battle.busy: return
    for unit_name in last:
        var living: Array = battle.state.units.filter(func(unit): return unit.companion and str(unit.name) == unit_name and int(unit.count) > 0)
        check(living.is_empty() or living.any(func(unit): return int(unit.hp) == int(last[unit_name])), "The health the log gives %s (%d) is the engine's (%s)" % [unit_name, int(last[unit_name]), str(living.map(func(unit): return int(unit.hp)))])

## Waits until a human may order a stack (or the battle is over).
func _human(battle: Control) -> void:
    while battle.busy or (battle.state.result == "ongoing" and not battle._deploying() and (not battle._human_turn() or battle.auto_battle)):
        await process_frame

func _concede(battle: Control) -> void:
    battle.retreat.pressed.emit()
    check(battle.confirm_retreat.visible and "Concede" in battle.confirm_retreat.title, "Conceding a skirmish asks first, in its own words")
    battle.confirm_retreat.confirmed.emit()
    battle.confirm_retreat.hide()
    await _settled(battle)

func _run() -> void:
    check(ClassDB.class_exists("UmmCombat"), "The native battle rules load")
    game = load("res://scenes/game.tscn").instantiate()
    game.skip_intro = true
    game.save_dir = "user://skirmish_smoke"
    root.add_child(game)
    await process_frame
    var entry: Button = game._menu_layer.find_child("Action_skirmish", true, false)
    check(entry != null and entry.text == "Battle skirmish" and not entry.tooltip_text.is_empty(), "The main menu offers Battle skirmish and says what it is")
    if entry == null:
        quit(1)
        return
    entry.pressed.emit()
    await process_frame
    screen = game.skirmish_screen()
    check(screen != null and screen.phase == "setup", "Battle skirmish opens its setup screen")
    screen_catalog = screen.catalog
    var staged: Variant = JSON.parse_string(FileAccess.get_file_as_string(screen.data_dir.path_join("abilities.json")))
    check(staged is Dictionary and not staged.get("abilities", []).is_empty(), "The staged abilities.json can be read")
    if staged is Dictionary:
        for ability in staged.get("abilities", []): ability_data[str(ability.id)] = ability
    screen.suggest_seed = 40
    await _full_crews()
    await _arena()
    await _versus_ai()
    await _hotseat()
    await _initiative_openers()
    await _effects()
    await _scatter()
    await _scatter(true)
    await _caller_powers()
    await _venom()
    check(_character_blows > 0, "The battles put blows on special characters through the log (%d)" % _character_blows)
    print("Skirmish smoke: %d blows on special characters were read in the logs." % _character_blows)
    print("Skirmish smoke: ", "PASS" if failures == 0 else "%d failures" % failures)
    quit(failures)

func _full_crews() -> void:
    screen.animation_speed = 0.02
    var setups := [["below", "giantkin", "open_flanks", 10], ["below", "giantkin", "field", 10], ["symmachy", "cruths", "narrow_ford", 1],
        ["reedfolk", "below", "broken_ground", 3]]
    for setup in setups:
        var form: Node = screen.page.get_node("Form")
        check(not form.has_node("Budget") and form.get_node("Seed").item_count == 11, "Alpha skips purchasing and offers all seeds")
        check(form.get_node("Layout").item_count == 4, "Open Flanks and the three evaluation boards are available")
        if setup == setups[0]:
            check(form.get_node("Seed").selected == 0, "New full crews default to fresh initiative rolls")
            check(_pick(form.get_node("Seed"), 10), "A fixed seed still reproduces an opening")
        else:
            for i in 4:
                check(_pick(form.get_node(["Faction1", "Faction2", "Layout", "Seed"][i]), setup[i]), "Alpha offers %s" % setup[i])
        screen.page.get_node("Begin").pressed.emit()
        await process_frame
        check(screen.phase == "battle", "Full crews go straight to deployment")
        if screen.phase != "battle": return
        check(screen.factions == setup.slice(0, 2) and screen.layout == setup[2] and screen.battle_seed == setup[3], "Alpha preserves the matchup, board and seed")
        var original: Array = screen.armies.duplicate(true)
        for action in (["Rematch", "Swap", "NewSetup"] if setup == setups[0] else ["NewSetup"]):
            var battle: Control = screen.battle
            await _settled(battle)
            check(int(battle.state.skirmish.budget) == 0 and screen.armies == original, "Alpha keeps the same unpriced armies")
            for side in ["player", "enemy"]:
                var units: Array = battle.state.units.filter(func(u): return u.side == side)
                var heroes: Array = units.filter(func(u): return not str(u.sc_class).is_empty())
                check(units.size() == 7 and heroes.size() == 2, "Five stacks and two characters deploy on each side")
                if screen.layout == "open_flanks":
                    check(battle.board.grid_width() == 15 and battle.board.grid_height() == 7, "Open Flanks gives the armies more space")
                    check(battle._hex_distance(heroes[0].cell, heroes[1].cell) == 4, "Each character starts on a separate flank")
                    for hero in heroes:
                        check(units.any(func(u): return u.sc_class == "" and battle._hex_distance(u.cell, hero.cell) == 1), "Each flank has an adjacent troop")
                var army: Array = screen.armies[screen.army_on(side)]
                for hero in heroes:
                    check(army.any(func(piece): return piece.get("class") == hero.sc_class and piece.level == 4 and piece.branches.size() == 2), "Each deployed character has its level 4 build")
            if setup == setups[0] and action == "Rematch":
                await _arena_actions(battle)
            await _concede(battle)
            battle.return_button.pressed.emit()
            await process_frame
            await process_frame
            screen.page.get_node(action).pressed.emit()
            await process_frame
    screen.page.get_node("Mode").pressed.emit()
    await process_frame
    check(screen.page.has_node("Form/Budget") and screen.battle_seed == -1, "Custom armies keep their own setup")

func _arena_actions(battle: Control) -> void:
    battle.give_orders()
    await _human(battle)
    for turn in 20:
        if battle.units[battle.state.active].sc_class == "below_hunter": break
        battle.issue("defend")
        await _human(battle)
    var blight: Dictionary = battle._active_ability("blight")
    check(not blight.is_empty(), "Brood Hunter reached its first turn")
    if blight.is_empty(): return
    await process_frame
    var cards: Array = battle.ability_buttons()
    check(cards.size() == 4 and battle._ability_box.position.y > battle.status.position.y, "Four powers appear in the bottom bar")
    for card in cards:
        var font: Font = card.get_theme_font("font")
        check(font.get_string_size(card.text, HORIZONTAL_ALIGNMENT_LEFT, -1, card.get_theme_font_size("font_size")).x < card.size.x, "Action name fits the button")
    var button: Button = battle._ability_box.get_node("Ability_blight")
    button.mouse_entered.emit()
    check("Blight" in battle.inspection.get_parsed_text(), "Hover explains the power")
    button.mouse_exited.emit()
    button.pressed.emit()
    battle._cell_hovered(Vector2i(3, 0), true)
    var cells: Array = battle.board.footprint
    check(cells.size() == 3 and [3, 0] in cells, "Blight previews its full line")
    battle._basic.pressed.emit()
    check(not battle.board.ability_mode and battle.board.footprint.is_empty(), "Basic mode cancels without spending the power")
    battle.press_ability("blight")
    battle._aim_click([3, 0])
    await _settled(battle)
    check(battle.state.zones.any(func(zone): return zone.cells == cells), "The placed zone matches its preview")
    var hunter: Dictionary = battle.units.values().filter(func(u): return u.sc_class == "below_hunter")[0]
    check(hunter.ability_list.any(func(a): return a.id == "blight" and a.spent), "Blight is spent after the Hunter casts it")
    check(battle.units[battle.state.active].sc_class != "below_hunter", "Casting Blight ends the Hunter's turn")

func _arena() -> void:
    var saved_budget: int = screen.budget
    var saved_factions: Array = screen.factions.duplicate()
    screen.animation_speed = 0.02
    for i in 8:
        screen.page.get_node("Arena").pressed.emit()
        await process_frame
        check(screen.phase == "arena", "Arena trials open from setup")
        screen.page.get_node("Trial%d" % i).pressed.emit()
        await process_frame
        check(screen.phase == "battle", "Arena trial %d starts" % i)
        if screen.phase != "battle": return
        var battle: Control = screen.battle
        await _settled(battle)
        var costs: Dictionary = battle.state.skirmish.cost
        check(int(costs.first) == screen.budget and int(costs.second) == screen.budget, "Arena armies spend the same gold")
        await _concede(battle)
        battle.return_button.pressed.emit()
        await process_frame
        await process_frame
        screen.page.get_node("NewSetup").pressed.emit()
        await process_frame
        check(screen.budget == saved_budget and screen.factions == saved_factions and screen.battle_seed == -1, "Arena leaves custom setup intact")

func _versus_ai() -> void:
    screen.battle_seed = 7
    screen.animation_speed = 0.02
    var form: Node = screen.page.get_node("Form")
    var offered: Array = []
    for item in form.get_node("Faction1").item_count: offered.append(form.get_node("Faction1").get_item_metadata(item))
    check(offered == ["cruths", "symmachy", "giantkin", "below", "reedfolk"], "All five battle rosters are offered (got %s)" % str(offered))
    for item in form.get_node("Faction1").item_count:
        var roster: Dictionary = screen._faction(str(offered[item]))
        check(roster.classes.size() == 2 and roster.classes.all(func(c): return int(c.max_level) == 18), "Each faction offers two characters with training through level 18")
        var called := str(screen._faction(str(offered[item])).name)
        check(form.get_node("Faction1").get_item_text(item) == called and form.get_node("Faction2").get_item_text(item) == called and called != str(offered[item]), "A faction is offered by the data's name: '%s'" % form.get_node("Faction1").get_item_text(item))
    var fields: Array = []
    for item in form.get_node("Layout").item_count: fields.append(form.get_node("Layout").get_item_metadata(item))
    var uneven: Array = screen.catalog.layouts.filter(func(entry): return not entry.symmetric).map(func(entry): return entry.id)
    check(not fields.is_empty() and fields.all(func(id): return id not in uneven), "Only even battlefields are offered (got %s)" % str(fields))
    check(form.get_node("Layout").get_item_metadata(form.get_node("Layout").selected) == "skirmish_13x7", "The 13 x 7 skirmish field is the default")
    for item in form.get_node("Layout").item_count:
        var field: Dictionary = screen.catalog.layouts.filter(func(entry): return entry.id == form.get_node("Layout").get_item_metadata(item))[0]
        var shown: String = form.get_node("Layout").get_item_text(item)
        var plain := shown.to_lower().replace(" ", "").replace("×", "x")
        check(plain.count("%dx%d" % [int(field.width), int(field.height)]) == 1 and "_" not in shown, "A battlefield is offered by a readable name with its size once: '%s'" % shown)
        if str(field.get("name", field.id)) != str(field.id): check(shown.count(str(field.name)) == 1 and shown.begins_with(str(field.name)), "…and by the data's display name, once: '%s'" % shown)
    var default_field: Dictionary = screen.catalog.layouts.filter(func(entry): return entry.id == "skirmish_13x7")[0]
    check(str(default_field.get("name", "")) != "skirmish_13x7" and not str(default_field.get("name", "")).is_empty(), "The default battlefield has a display name in the data: '%s'" % str(default_field.get("name", "")))
    check(form.get_node("Budget").item_count == screen.catalog.budgets.size(), "The gold choices are the catalogue's budgets")
    check(_pick(form.get_node("Faction1"), "cruths") and _pick(form.get_node("Faction2"), "symmachy"), "Both factions can be chosen")
    check(_pick(form.get_node("Opponent"), "ai"), "The AI can be chosen as the opponent")
    # The purse: the smallest the catalogue offers that pays for the two characters with a small
    # body of troops, and for the three-character army the engine must refuse on the rule alone.
    var defender := {"class": "cruth_defender", "level": 2, "branches": [_branch_for("cruth_defender", "drag_out")]}
    var changer_one := {"class": "cruth_booster", "level": 1, "branches": []}
    var purse := _budget_for([
        [{"id": "woad_runner", "count": 8}, {"id": "cruth_slinger", "count": 4}, defender, changer_one],
        [{"id": "woad_runner", "count": 1}, defender, changer_one, {"class": "cruth_booster", "level": 1, "branches": []}]])
    check(_pick(form.get_node("Budget"), purse), "%d gold can be chosen" % purse)
    check(form.get_node("Budget").get_item_text(form.get_node("Budget").selected) == "%d gold" % purse, "The gold choice reads as gold: '%s'" % form.get_node("Budget").get_item_text(form.get_node("Budget").selected))
    check(screen.budget == purse and screen.layout == "skirmish_13x7", "The setup holds the chosen gold and field")
    screen.page.get_node("Begin").pressed.emit()
    await process_frame
    check(screen.phase == "build" and screen.building == 0, "Buy the armies opens Player 1's army builder")
    check(screen.rows_box.get_child_count() == int(screen.catalog.rule.slots), "The builder has one row per army slot (%d)" % int(screen.catalog.rule.slots))
    # An empty army: Ready is shut and the engine's own words say why.
    var empty := _engine_check([])
    check(screen.ready_button.disabled and not empty.ok, "An empty army cannot be readied")
    check(not str(empty.error).is_empty() and screen.error_label.text == str(empty.error), "The builder shows the engine's reason for an empty army: '%s'" % screen.error_label.text)
    # Build a veteran in the same slot controls used by the player. Mix moves and stats.
    await _fill(3, {"class": "cruth_booster"}, 10)
    var veteran: Dictionary = screen._class(screen._faction("cruths"), "cruth_booster")
    var picked := 0
    for node in veteran.tree:
        if node.choice.is_empty() or int(node.level) > 10: continue
        if not str(node.requires).is_empty() and node.requires not in screen.armies[0][2].branches: continue
        var option: Dictionary = node.choice[1 if int(node.level) in [7, 10] else 0]
        var pick: Button = _row(3).find_child("Option_" + str(option.id), true, false)
        check(pick != null, "A level-ten character can take %s" % str(option.name))
        if pick == null: continue
        pick.pressed.emit()
        await process_frame
        picked += 1
    check(picked == 6 and screen.armies[0][2].branches.size() == picked, "The builder retains the path and five later training choices")
    _row(3).get_node("Line/Level").value = 18
    await process_frame
    for level in range(11, 19):
        var open_buttons: Array = _row(3).find_children("Option_*", "Button", true, false)
        check(open_buttons.size() == (picked + 1) * 2, "Only the next pair opens at level %d" % level)
        var training: Button = open_buttons.back()
        training.pressed.emit()
        await process_frame
        picked += 1
    check(screen.armies[0][2].branches.size() == 14, "Level 18 retains the full build")
    _row(3).get_node("Line/Level").value = 10
    await process_frame
    check(screen.armies[0][2].branches.size() == 6, "Lowering the level removes late training")
    # Two class characters and troops, through the rows; the troops are sized from the gold the engine says is left.
    await _fill(3, {"class": "cruth_defender"}, 2)
    await _fill(4, {"class": "cruth_booster"}, 1)
    var runners: int = await _afford(1, "woad_runner", 0.6)
    var slingers: int = await _afford(2, "cruth_slinger", 1.0)
    print("Skirmish smoke: Player 1 buys %d woad runners and %d slingers beside the two characters, for %d of %d gold." % [runners, slingers, int(screen.last_check.get("cost", 0)), purse])
    check(runners >= 8 and slingers >= 2, "The purse buys a body of troops beside the characters (%d runners, %d slingers)" % [runners, slingers])
    var options: Array = _row(3).find_children("Option_*", "Button", true, false)
    check(options.size() == 2, "A level-2 class character shows its two paths to choose from (got %d)" % options.size())
    if options.size() == 2:
        check("\n" in options[0].text and options[0].text.length() > 20, "Each path is described on its button: '%s'" % options[0].text.replace("\n", " / "))
        options[0].pressed.emit()
        await process_frame
        await process_frame
        check(screen.armies[0][2].branches.size() == 1, "Clicking a path chooses it")
        options = _row(3).find_children("Option_*", "Button", true, false)
        check(options.size() == 2 and options[0].button_pressed and not options[1].button_pressed, "The chosen path stays marked")
        check("CHOSEN" in options[0].text and "click to" in options[1].text, "The taken path says so and the other says it can be clicked: '%s' / '%s'" % [options[0].text.get_slice("\n", 0), options[1].text.get_slice("\n", 0)])
        options[1].pressed.emit()
        await process_frame
        await process_frame
        options = _row(3).find_children("Option_*", "Button", true, false)
        check(options.size() == 2 and options[1].button_pressed and not options[0].button_pressed and screen.armies[0][2].branches.size() == 1, "Clicking the other path switches to it")
        options[0].pressed.emit()
        await process_frame
        await process_frame
    check(_row(4).find_children("Option_*", "Button", true, false).is_empty(), "A level-1 character has no path to choose yet")
    await _check_path_text(5)
    # A level that needs a path, not yet chosen: the refusal is the engine's `error` (names), never its `detail` (ids).
    await _fill(4, {"class": "cruth_booster"}, 2)
    var pathless := _engine_check(screen.army_json(screen.armies[0]))
    check(not pathless.ok and screen.error_label.text == str(pathless.error), "A character whose level needs a path is refused in the engine's words: '%s'" % screen.error_label.text)
    check(str(pathless.error) != str(pathless.detail) and str(pathless.detail) not in screen.error_label.text, "The builder shows the refusal in the player's names, not the ids of '%s'" % str(pathless.detail))
    check("pick ONE" in _row(4).get_node("Choice/Lead").text, "The open choice is announced as a choice: '%s'" % _row(4).get_node("Choice/Lead").text.replace("\n", " "))
    _row(4).get_node("Line/Level").value = 1
    await process_frame
    await process_frame
    # A third special character: refused (the troops are cut to one stack of one first, so gold is not the reason).
    var kept: Array = [screen.armies[0][0].duplicate(), screen.armies[0][1].duplicate()]
    check(_pick(_row(2).get_node("Line/Kind"), {}), "A slot can be emptied again")
    await process_frame
    await process_frame
    _row(1).get_node("Line/Count").value = 1
    await _fill(5, {"class": "cruth_booster"}, 1)
    var crowded := _engine_check(screen.army_json(screen.armies[0]))
    check(not crowded.ok and int(crowded.left) >= 0, "Three characters are refused with gold to spare, so the rule is the reason (%d gold left)" % int(crowded.left))
    check("special character" in str(crowded.error) and str(int(screen.catalog.rule.max_specials)) in str(crowded.error) and "gold" not in str(crowded.error), "The engine refuses a third special character, naming the limit and not the gold: '%s'" % str(crowded.error))
    check(screen.error_label.text == str(crowded.error) and screen.ready_button.disabled and not screen.confirm_army() and screen.phase == "build", "The builder shows that refusal and Ready stays shut")
    check(_pick(_row(5).get_node("Line/Kind"), {}), "The third character can be taken out again")
    await process_frame
    await process_frame
    # No troop stack: refused.
    check(_pick(_row(1).get_node("Line/Kind"), {}), "The last troop slot can be emptied")
    await process_frame
    await process_frame
    var troopless := _engine_check(screen.army_json(screen.armies[0]))
    check(not troopless.ok and "troop" in str(troopless.error), "The engine refuses an army with no troop stack: '%s'" % str(troopless.error))
    check(screen.error_label.text == str(troopless.error) and screen.ready_button.disabled and not screen.confirm_army() and screen.phase == "build", "The builder shows that refusal and Ready stays shut")
    await _fill(1, {"id": str(kept[0].id)}, int(kept[0].count))
    await _fill(2, {"id": str(kept[1].id)}, int(kept[1].count))
    var army: Array = screen.army_json(screen.armies[0])
    check(army.size() == 4 and army[2].get("class", "") == "cruth_defender" and int(army[2].level) == 2, "The army holds the troops and the characters picked in the rows")
    var verdict := _engine_check(army)
    check(verdict.ok and screen.last_check.ok and not screen.ready_button.disabled, "A legal army opens Ready (engine: %s)" % str(verdict))
    check(str(int(verdict.cost)) in screen.total_label.text and str(int(verdict.left)) in screen.total_label.text, "Cost and gold left are the engine's: '%s'" % screen.total_label.text)
    check(_row(1).get_node("Line/Cost").text == "%d gold" % int(_engine_check([army[0]]).cost), "Each row shows the engine's price for its slot")
    _row(3).get_node("Line/Kind").item_selected.emit(_row(3).get_node("Line/Kind").selected)   # touch the row: its details show
    await process_frame
    await process_frame
    var defender_class: Dictionary = screen._class(screen._faction("cruths"), "cruth_defender")
    var signature: Dictionary = defender_class.tree[0].abilities[0]
    var details: String = screen.detail.get_parsed_text()
    check(str(signature.name) in details and str(signature.description) in details, "The details panel explains the class's abilities (%s)" % str(signature.name))
    check(signature.has("aura") and Board.aura_gives(signature.aura) in details, "…with an aura's numbers from the catalogue: '%s'" % Board.aura_gives(signature.get("aura", {})))
    check(Board.STYLE_HELP[str(defender_class.style)] in details, "The style word is explained where the class is described")
    check("turn order" in details and "hexes a stack walks" in details, "Speed and Moves are told apart in the details")
    # Over budget: the engine refuses, in its words; Ready shuts.
    var crowd := int(_row(1).get_node("Line/Count").max_value)   # as many as the stepper allows
    _row(1).get_node("Line/Count").value = crowd
    await process_frame
    var broke := _engine_check(screen.army_json(screen.armies[0]))
    check(not broke.ok and int(broke.left) < 0, "%d Woad Runners are over budget (%d gold of %d)" % [crowd, int(broke.cost), purse])
    check(screen.error_label.text == str(broke.error) and "gold" in screen.error_label.text, "The over-budget refusal is the engine's text: '%s'" % screen.error_label.text)
    check(str(int(broke.cost)) in str(broke.error) and str(absi(int(broke.left))) in str(broke.error) and str(purse) in str(broke.error), "…and it gives the price, how much too much, and the gold there is: '%s'" % str(broke.error))
    check(str(absi(int(broke.left))) not in screen.total_label.text and str(int(broke.cost)) in screen.total_label.text, "The total does not say the refusal a second time: '%s'" % screen.total_label.text)
    # Five-digit prices stay inside the slots panel, unclipped.
    var frame: Rect2 = screen.rows_box.get_parent().get_global_rect()
    for slot in int(screen.catalog.rule.slots):
        var price: Label = _row(slot + 1).get_node("Line/Cost")
        var needed: float = price.get_theme_font("font").get_string_size(price.text, HORIZONTAL_ALIGNMENT_LEFT, -1, price.get_theme_font_size("font_size")).x
        check(frame.grow(0.5).encloses(price.get_global_rect()), "Slot %d: the price column stays inside the slots panel (%s in %s)" % [slot + 1, str(price.get_global_rect()), str(frame)])
        check(needed <= price.size.x, "Slot %d: the price '%s' fits its column (%d of %d px)" % [slot + 1, price.text, int(needed), int(price.size.x)])
    var dearest := _price([{"id": "woad_runner", "count": crowd}])
    check(_row(1).get_node("Line/Cost").text == "%d gold" % dearest, "The row shows the engine's price for the crowd: '%s'" % _row(1).get_node("Line/Cost").text)
    if dearest < 10000: print("NOTE: at these prices %d Woad Runners cost %d gold: no five-digit price was measured in the price column." % [crowd, dearest])
    check(screen.ready_button.disabled and not screen.confirm_army() and screen.phase == "build", "An over-budget army cannot be readied")
    _row(1).get_node("Line/Count").value = runners
    await process_frame
    check(not screen.ready_button.disabled, "Back within the gold, Ready opens again")
    screen.ready_button.pressed.emit()
    await process_frame
    check(screen.phase == "battle" and is_instance_valid(screen.battle), "Ready against the AI goes to the battlefield")
    if screen.phase != "battle": return
    var foe: Array = screen.army_json(screen.armies[1])
    var bought: Dictionary = screen.last_suggestion
    var asked: Dictionary = JSON.parse_string(screen.bridge.skirmish_suggest(ProjectSettings.globalize_path(screen.data_dir), "symmachy", screen.budget, int(bought.seed)))
    check(bought.ok and bought.faction == "symmachy" and asked.ok and JSON.stringify(foe) == JSON.stringify(screen.army_json(screen.slots_from(asked.army))), "The AI's army is the engine's suggestion for its faction, gold and seed")
    check(screen.armies[1].size() == int(screen.catalog.rule.slots), "…padded with empty slots to the slot count")
    var foe_verdict := _engine_check(foe)
    var foe_characters: Array = foe.filter(func(piece): return piece.has("class"))
    check(foe_verdict.ok and foe.size() >= 2, "The AI's ready-made army passes the engine's check (%s)" % str(foe_verdict))
    check(foe_characters.size() >= 1 and foe_characters.size() <= int(screen.catalog.rule.max_specials), "The AI brings special characters, within the limit (%d)" % foe_characters.size())
    var battle: Control = screen.battle
    await _settled(battle)
    var state: Dictionary = battle.state
    check(state.skirmish != null and int(state.width) == 13 and int(state.height) == 7 and state.control.enemy == "ai" and not state.hotseat, "The battle is a skirmish on the 13 x 7 field against the AI")
    check(battle._deploying() and battle.begin_button.visible and not battle.handover.visible, "The battle opens with deployment (no hand-over against the AI)")
    check("deployment zone" in battle.legend.get_parsed_text() and "gold border" in battle.legend.get_parsed_text().to_lower() and battle.legend.visible, "The key says how the deployment zone is marked: '%s'" % battle.legend.get_parsed_text().get_slice("\n", 0))
    check("gold border" in battle.status.get_parsed_text() and "gold border" in battle.inspection.get_parsed_text(), "The deployment help names the zone the same way")
    check(battle.history.any(func(line: String): return "Before the battle" in line), "The log opens with the deployment help")
    # Special characters: a token in their side's colour, painted from the class name, on the board and in the turn bar.
    var painted := {}
    for unit in state.units:
        var figure: Node2D = battle.board.actors[unit.key]
        var count_colour: Color = figure.get_node("Count").get_theme_color("font_color")
        check(count_colour.is_equal_approx(Color("b9e0cc") if unit.player else Color("ffb6a0")), "%s's count is in its side's colour" % unit.name)
        if str(unit.sc_class).is_empty(): continue
        var sprite := figure.get_node_or_null("Sprite") as Sprite2D
        check(sprite != null and sprite.texture is AtlasTexture, "%s has a painted figure" % unit.name)
        if not sprite: continue
        check(sprite.texture == Board.unit_texture(unit.sc_class) and sprite.flip_h != unit.player, "%s wears its class art and faces the other side" % unit.name)
        painted[unit.side] = true
    check(painted.size() == 2, "Both sides field special characters to tell apart")
    # Deployment: pick a stack up and stand it on a free hex of the zone, with real clicks.
    var mover: Dictionary = state.units.filter(func(unit): return unit.player)[0]
    var spot: Array = state.deploy_zone.filter(func(cell): return battle._unit_at(cell).is_empty() and battle._obstacle_at(cell).is_empty())[0]
    _click(battle.board, battle.board.cell_point(mover.cell))
    _click(battle.board, battle.board.cell_point(spot))
    await _settled(battle)
    check(battle.units[mover.key].cell == spot, "A stack is placed in the deployment zone by clicking it and a green hex")
    battle.begin_button.pressed.emit()
    await _human(battle)
    check(not battle._deploying(), "Finish placement starts the battle")
    check("Before the battle" not in battle.log_view.get_parsed_text() and "The battle begins" in battle.log_view.get_parsed_text(), "Once the battle starts the deployment help leaves the log")
    check(battle.order_caption.visible and "NEXT" in battle.order_caption.text and "YOUR TURN" in battle.turn_label.text, "Arena names the acting side and previews upcoming stacks")
    check(battle.board.position.y < 160, "The board uses the former initiative space")
    battle._log_toggle.pressed.emit()
    check(battle.log_view.visible and not battle.inspection.visible, "Battle log opens in the side panel")
    battle._log_toggle.pressed.emit()
    check(not battle.log_view.visible and battle.inspection.visible, "Unit details return after closing the log")
    # Auras: reach is drawn from the ability list, and the inspector lists passive / aura abilities.
    var warder: Dictionary = battle.state.units.filter(func(unit): return unit.sc_class == "cruth_defender")[0]
    var ward: Dictionary = warder.ability_list.filter(func(ability): return ability.kind == "aura")[0]
    check(battle.board.aura_reach(warder) == int(ward.aura.radius), "An aura ability's reach is read from the unit's ability list")
    var areas: Array = battle.board.aura_areas(warder)
    check(areas.size() == 1 and areas[0].kind == Board.aura_kind(ward.aura) and Board.AURA_COLORS.has(areas[0].kind), "An aura's reach is coloured by what it gives (%s)" % str(areas))
    battle._cell_hovered(Vector2i(warder.cell[0], warder.cell[1]), true)
    var read: String = battle.inspection.get_parsed_text()
    check(Board.aura_gives(ward.aura) in read and str(ward.name) in read and str(ward.description) in read, "The inspector lists a character's aura with the engine's numbers: '%s'" % Board.aura_gives(ward.aura))
    check(Board.STYLE_HELP[str(warder.style)] in read and "turn order" in read, "The inspector explains the style word and tells Speed from Moves")
    battle._cell_hovered(Vector2i.ZERO, false)
    check("aura" in battle.legend.get_parsed_text() and Board.AURA_WORDS[areas[0].kind] in battle.legend.get_parsed_text(), "The key says what the outlined areas are: '%s'" % battle.legend.get_parsed_text())
    var open_hexes: Array = battle.board.grid_cells().filter(func(cell): return battle._unit_at(cell).is_empty() and battle._hex_distance(cell, warder.cell) <= int(ward.aura.radius))
    if not open_hexes.is_empty() and battle._human_turn():
        battle._cell_hovered(Vector2i(open_hexes[0][0], open_hexes[0][1]), true)
        check("Inside %s's %s" % [warder.name, str(ward.name)] in battle.status.get_parsed_text(), "Pointing at a hex inside an aura's outline says whose aura it is: '%s'" % battle.status.get_parsed_text())
        battle._cell_hovered(Vector2i.ZERO, false)
    var warded: Array = battle.state.units.filter(func(unit): return int(unit.aura_bonus) > 0 and int(unit.count) > 0)
    check(not warded.is_empty() and "D+" in battle.board.chip_texts(warded[0].key), "A stack inside a defence aura carries a defence chip")
    check(not warded.is_empty() and "Chips" in battle.legend.get_parsed_text() and battle.legend.get_content_height() <= battle.legend.size.y, "The key explains the chips and fits its place")
    check(_check_chips(battle, "Skirmish, packed lines") >= 2, "Several packed stacks carry chips")
    if not warded.is_empty():
        battle._cell_hovered(Vector2i(warded[0].cell[0], warded[0].cell[1]), true)
        check("From auras nearby" in battle.inspection.get_parsed_text() and "+%d defence" % int(warded[0].aura_bonus) in battle.inspection.get_parsed_text(), "Pointing at a stack gives the numbers behind its chips")
        battle._cell_hovered(Vector2i.ZERO, false)
    # An ability through its button: lit hexes are the engine's targets; a click on one uses it.
    var used := ""
    for turn in 24:
        if battle.state.result != "ongoing" or not used.is_empty(): break
        var buttons: Array = battle.ability_buttons().filter(func(button): return not button.disabled)
        var listed: Array = battle.state.active_abilities.filter(func(ability): return ability.kind == "active")
        check(battle.ability_buttons().size() == listed.size(), "One button per active ability of the stack whose turn it is")
        for ability in battle.state.active_abilities:
            if ability.kind != "active":
                check(battle.ability_buttons().all(func(button): return button.get_meta("ability") != ability.id), "Auras and passives are not buttons")
        if buttons.is_empty():
            for button in battle.ability_buttons():   # shown but shut: the reason is the engine's
                var shut: Dictionary = battle._active_ability(button.get_meta("ability"))
                check(not shut.usable and str(shut.reason) in button.tooltip_text and not str(shut.reason).is_empty(), "A shut ability button gives the engine's reason")
                button.mouse_entered.emit()
                var why: String = battle.status.get_parsed_text()
                _check_lines(battle, "over the shut button of %s" % str(shut.name))
                check(why.find(str(shut.reason)) >= 0 and why.find(str(shut.reason)) < 60, "Pointing at a shut button puts the reason first in the status line: '%s'" % why)
                button.mouse_exited.emit()
                check(battle.defend.position.x + battle.defend.size.x <= 1232.0, "Defend stays inside the panel beside a shut ability button (ends at %d)" % int(battle.defend.position.x + battle.defend.size.x))
            check(battle.issue("defend"), "A stack with no ability to use defends")
            await _human(battle)
            continue
        var button: Button = buttons[0]
        var ability: Dictionary = battle._active_ability(button.get_meta("ability"))
        check(str(ability.name) in button.text and str(ability.description) in button.tooltip_text, "The button names the ability and its tooltip describes it")
        var tip: Control = button._make_custom_tooltip(button.tooltip_text)
        var long_line: bool = Array(button.tooltip_text.split("\n")).any(func(line: String): return line.length() > 60)
        check((tip == null and not long_line) or (tip != null and tip.get_combined_minimum_size().x <= 460.0 and tip.text == button.tooltip_text), "An ability button's tooltip wraps inside a box narrower than the window")
        if tip != null: tip.free()
        button.mouse_entered.emit()
        check(str(ability.name) in battle.status.get_parsed_text(), "Pointing at an ability button names it in the status line")
        _check_lines(battle, "over the button of %s" % str(ability.name))
        button.mouse_exited.emit()
        var obstacles_before: int = battle.state.obstacles.size()
        var actor: String = battle.state.active
        button.pressed.emit()
        if str(ability.targeting) in ["self", "none"]:
            check(battle.busy, "An ability that needs no target fires at once")
        else:
            check(battle.board.ability_mode and battle.board.ability_targets == ability.targets and not ability.targets.is_empty(), "Pressing the button lights the engine's target hexes")
            check(not battle.inspection.scroll_active and battle.inspection.get_content_height() <= battle.inspection.size.y, "While aiming, the whole unit panel is readable without scrolling (%d of %d px)" % [battle.inspection.get_content_height(), int(battle.inspection.size.y)])
            check(battle.inspection.position.y + battle.inspection.size.y <= battle._ability_box.position.y, "…and ends above the ability buttons")
            check(battle.defend.visible and battle._ability_box.position.x + battle._ability_box.size.x <= battle.defend.position.x and battle.defend.position.y == battle._ability_box.position.y, "Defend stands beside the ability buttons, not under them")
            check(battle.defend.position.x + battle.defend.size.x <= 1232.0, "…inside the panel (ends at %d)" % int(battle.defend.position.x + battle.defend.size.x))
            check(battle.legend.get_content_height() <= battle.legend.size.y, "…and the key still fits (%d of %d px)" % [battle.legend.get_content_height(), int(battle.legend.size.y)])
            check(str(ability.name) in battle.legend.get_parsed_text(), "The key says what the lit hexes are for")
            check(str(ability.name).to_upper() in battle.status.get_parsed_text(), "The status line says what is being aimed")
            _check_lines(battle, "while aiming %s" % str(ability.name))
            var off: Array = battle.board.grid_cells().filter(func(cell): return cell not in ability.targets)
            if not off.is_empty():
                _click(battle.board, battle.board.cell_point(off[0]))
                check(not battle.busy and battle.board.ability_mode and "cannot be used there" in battle.history[-1], "A click off the lit hexes uses nothing and says so")
            var aim: Array = ability.targets[0]
            _click(battle.board, battle.board.cell_point(aim))
            if not battle.busy and not battle._ability_step.is_empty():
                # An attack with several standing hexes, or a slide: a second lit hex finishes it.
                check(battle.board.ability_anchor == aim and not battle.board.ability_targets.is_empty(), "The target chosen, the second hexes of %s are lit" % str(ability.name))
                _click(battle.board, battle.board.cell_point(battle.board.ability_targets[0]))
            check(battle.busy, "A click on a lit hex uses the ability")
            await _settled(battle)
            if str(ability.targeting) == "empty_hex":
                check(battle.state.obstacles.size() > obstacles_before and not battle._obstacle_at(aim).is_empty(), "The obstacle the ability raised stands on the board")
        await _human(battle)
        used = str(ability.name)
        check(battle.history.any(func(line: String): return "uses " + used in line), "The combat log records the ability: '%s'" % used)
        var again: Dictionary = {}
        for item in battle.units[actor].ability_list:
            if item.id == ability.id: again = item
        if int(ability.cooldown) > 0: check(int(again.get("cooldown_left", 0)) > 0, "A used ability is on cooldown")
    check(not used.is_empty(), "An ability was used through its button")
    # The warning over the field with more to say than one line holds: two small lines on a dark
    # backing; with more than those hold, the shorter wording. Never a cut line. (The stacks named
    # are the ones on the field; the battle's own warning is put back afterwards.)
    var foes: Array = battle.state.units.filter(func(unit): return not unit.player and int(unit.count) > 0).map(func(unit): return battle._unit_label(unit.key))
    if not foes.is_empty():
        var two_lines := "⚠ Tarian is exposed to %s; Bachwr is exposed to %s." % [", ".join(foes), ", ".join(foes.slice(0, 2))]
        battle._show_warning([two_lines, "⚠ Tarian is exposed to %d enemy stacks; Bachwr is exposed to 2 enemy stacks." % foes.size()])
        check(battle.warning.get_content_height() <= battle.warning.size.y, "A long warning shows all of its text (%d of %d px): '%s'" % [battle.warning.get_content_height(), int(battle.warning.size.y), battle.warning.get_parsed_text()])
        check(battle.warning.size.y <= 24.0 or battle._warning_back.visible, "A warning of two lines stands on its dark backing")
        var endless := "⚠ Tarian is exposed to %s." % ", ".join(foes + foes + foes + foes + foes)
        battle._show_warning([endless, "⚠ Tarian is exposed to %d enemy stacks." % (foes.size() * 5)])
        check(battle.warning.get_content_height() <= battle.warning.size.y and "enemy stacks" in battle.warning.get_parsed_text(), "A warning too long for two lines counts the stacks instead of being cut: '%s'" % battle.warning.get_parsed_text())
        battle._update_status()
        check(battle.warning.get_content_height() <= battle.warning.size.y, "The battle's own warning is back and fits")
    _check_chips(battle, "Skirmish, after an ability")
    # Auto-battle to the end.
    if battle.state.result == "ongoing":
        battle.auto_button.button_pressed = true
        check(battle.auto_battle, "Auto-battle switches on")
    var log_end := ""
    while battle.state.result == "ongoing" or battle.busy:
        await process_frame
        # Between actions: what the log has said so far, and the lines around the field.
        if not battle.busy and not battle.history.is_empty() and battle.history[-1] != log_end:
            log_end = battle.history[-1]
            _check_log(battle)
            _check_lines(battle, "during auto-battle")
    _check_log(battle)
    var final: Dictionary = battle.state.duplicate(true)
    check(str(final.battle.winner) in ["player", "enemy"], "The battle ends with a winner")
    check(battle.return_button.visible and "losses" in battle.return_button.text, "The finished battle offers the result screen")
    check(not battle.defend.visible and not battle.retreat.visible and not battle.auto_button.visible and battle.ability_buttons().is_empty(), "Once the battle is over only the way on is left on the panel")
    check(battle._band_note.visible and battle.initiative.get_child_count() == 0, "The turn-order band is not left empty")
    for side in ["player", "enemy"]:
        check("%s: %d of %d troops lost" % [battle.side_names[side], int(final.battle.sides[side].troops_lost), int(final.battle.sides[side].troops)] in battle._band_note.text, "…it says what the battle cost %s" % battle.side_names[side])
    check(battle.turn_label.text not in battle.inspection.get_parsed_text() and "HOLDS THE FIELD" in battle.turn_label.text, "The verdict is said once on the battle screen")
    for side in ["player", "enemy"]:
        var cost: Dictionary = final.battle.sides[side]
        check(int(cost.troops_lost) + int(cost.characters_fallen) > 0, "The battle was fought to a real end: %s took losses" % battle.side_names[side])
    battle.return_button.pressed.emit()
    await process_frame
    await process_frame
    check(screen.phase == "result" and not is_instance_valid(screen.battle), "The result screen follows the battle")
    _check_result(final)
    # Rematch: the same armies, the same sides.
    var first_before: Array = screen.army_json(screen.armies[0])
    screen.page.get_node("Rematch").pressed.emit()
    await process_frame
    check(screen.phase == "battle" and screen.army_json(screen.armies[0]) == first_before, "Rematch starts a new battle with the same armies")
    battle = screen.battle
    await _settled(battle)
    check(not battle.state.skirmish.swap_sides and battle.state.skirmish.first_army == "player", "A rematch keeps the sides")
    await _concede(battle)
    check(battle.state.result != "ongoing" and battle.state.conceded == "player" and battle.state.battle.winner == "enemy", "Conceding gives the field to the other side")
    battle.return_button.pressed.emit()
    await process_frame
    await process_frame
    check(screen.phase == "result" and "THE AI WINS" in screen.page.get_node("Winner").text, "The result names the winner after a concession: '%s'" % screen.page.get_node("Winner").text)
    # Swap: the same armies, sides toggled.
    check(screen.page.get_node("Swap").text == "Swap armies", "Against the AI the swap button says what it swaps")
    screen.page.get_node("Swap").pressed.emit()
    await process_frame
    check(screen.phase == "battle" and screen.swap_sides, "Swap starts a new battle")
    battle = screen.battle
    await _settled(battle)
    check(battle.state.skirmish.swap_sides and battle.state.skirmish.first_army == "enemy", "The engine was started with swap_sides on")
    var their_troops: Array = screen._faction("symmachy").units.map(func(unit): return str(unit.id))
    check(battle.state.units.any(func(unit): return unit.player and str(unit.id) in their_troops), "After the swap the player commands the other army")
    await _concede(battle)
    battle.return_button.pressed.emit()
    await process_frame
    await process_frame
    check(screen.phase == "result", "The swapped battle ends on the result screen")
    check(str(screen._faction("symmachy").name) in screen.page.get_node("Title_player").text, "The result says which army each side commanded: '%s'" % screen.page.get_node("Title_player").text)
    screen.page.get_node("NewSetup").pressed.emit()
    await process_frame
    check(screen.phase == "setup", "New setup returns to the setup screen")

## The result screen's numbers are state.battle.sides, word for word, and its
## stack lines are state.battle.per_stack, adding up to those totals.
func _check_result(final: Dictionary) -> void:
    var winner := str(final.battle.winner)
    check(screen.commander_name(winner).to_upper() in screen.page.get_node("Winner").text, "The result names the winner: '%s'" % screen.page.get_node("Winner").text)
    var characters := {}
    for unit in final.units:
        if unit.companion: characters[unit.key] = true
    for side in ["player", "enemy"]:
        var record: Dictionary = final.battle.sides[side]
        var text: String = screen.page.get_node("Losses_" + side).text
        check("Troop stacks wiped out: %d of %d" % [int(record.stacks_lost), int(record.stacks)] in text, "%s: stacks lost match the engine (%s)" % [side, text.replace("\n", " | ")])
        check("Troops lost: %d of %d" % [int(record.troops_lost), int(record.troops)] in text, "%s: troops lost match the engine" % side)
        check("Special characters fallen: %d of %d" % [int(record.characters_fallen), int(record.characters)] in text, "%s: characters fallen match the engine" % side)
        var lines: PackedStringArray = screen.page.get_node("Stacks_" + side).text.split("\n", false)
        var entries: Array = final.battle.per_stack.filter(func(entry): return entry.side == side)
        check(lines.size() == entries.size() and entries.size() == int(record.stacks) + int(record.characters), "%s: one line per stack fielded (%d lines, %d stacks)" % [side, lines.size(), entries.size()])
        var troops_lost := 0
        var wiped := 0
        var fell := 0
        for index in mini(lines.size(), entries.size()):
            var entry: Dictionary = entries[index]
            if characters.has(entry.key):
                var down: bool = int(entry.lost) >= int(entry.start)
                fell += 1 if down else 0
                check(lines[index] == "%s — %s" % [str(entry.name), "fell" if down else "still standing"], "%s: the line for %s says whether it fell: '%s'" % [side, entry.name, lines[index]])
                if down: check(str(entry.name) in record.fallen, "%s: %s is among the engine's fallen" % [side, entry.name])
            else:
                troops_lost += int(entry.lost)
                wiped += 1 if int(entry.lost) >= int(entry.start) else 0
                check(lines[index].begins_with("%s — lost %d of %d" % [str(entry.name), int(entry.lost), int(entry.start)]), "%s: the line for %s gives lost of started: '%s'" % [side, entry.name, lines[index]])
        check(troops_lost == int(record.troops_lost) and wiped == int(record.stacks_lost) and fell == int(record.characters_fallen), "%s: the stack lines add up to the side's totals (%d lost, %d wiped out, %d fell)" % [side, troops_lost, wiped, fell])
        check((screen.page.get_node_or_null("Badge_" + side) != null) == (side == winner), "%s: only the winner carries the WINNER badge" % side)
        var colour: Color = screen.page.get_node("Title_" + side).get_theme_color("font_color")
        check(colour.is_equal_approx(screen.CombatView.FRIEND if side == "player" else screen.CombatView.FOE), "%s: the result keeps the side's colour from the battle, win or lose" % side)

func _hotseat() -> void:
    var form: Node = screen.page.get_node("Form")
    check(_pick(form.get_node("Opponent"), "human"), "A second player can be chosen as the opponent")
    check("Player 2" in screen.page.get_node("Next").text, "The setup says the screen will be handed over")
    screen.page.get_node("Begin").pressed.emit()
    await process_frame
    check(screen.phase == "build" and screen.building == 0 and "hand the screen" in screen.ready_button.text, "Player 1 builds first and Ready says the screen is handed over")
    screen.page.get_node("Suggest").pressed.emit()
    await process_frame
    await process_frame
    check(not screen.ready_button.disabled and screen.army_json(screen.armies[0]).size() >= 2, "Suggest an army fills a legal army")
    var suggested: Dictionary = screen.last_suggestion
    var from_bridge: Dictionary = JSON.parse_string(screen.bridge.skirmish_suggest(ProjectSettings.globalize_path(screen.data_dir), screen.factions[0], screen.budget, int(suggested.seed)))
    check(suggested.ok and from_bridge.ok and JSON.stringify(screen.army_json(screen.armies[0])) == JSON.stringify(screen.army_json(screen.slots_from(from_bridge.army))), "The suggested army is the engine's for this faction, gold and seed")
    check(int(from_bridge.cost) == int(screen.last_check.cost) and str(int(from_bridge.left)) in screen.total_label.text, "…at the engine's price: '%s'" % screen.total_label.text)
    screen.page.get_node("Suggest").pressed.emit()
    await process_frame
    await process_frame
    check(int(screen.last_suggestion.seed) != int(suggested.seed) and not screen.ready_button.disabled, "Each press asks the engine with a fresh seed")
    # No army can be suggested (no gold): the engine's reason is shown, the slots are kept.
    var before: String = JSON.stringify(screen.army_json(screen.armies[0]))
    var purse: int = screen.budget
    var cheapest := purse
    for unit in screen._faction(screen.factions[0]).units: cheapest = mini(cheapest, int(unit.cost_gold))
    screen.budget = maxi(0, cheapest - 1)   # one gold short of the cheapest troop
    screen.page.get_node("Suggest").pressed.emit()
    await process_frame
    await process_frame
    check(not screen.last_suggestion.ok and not str(screen.last_suggestion.error).is_empty() and str(screen.last_suggestion.error) in screen.error_label.text, "When the engine can suggest nothing, its reason is shown: '%s'" % screen.error_label.text)
    check(JSON.stringify(screen.army_json(screen.armies[0])) == before, "…and the army on screen is kept")
    screen.budget = purse
    screen.page.get_node("Suggest").pressed.emit()
    await process_frame
    await process_frame
    check(not screen.ready_button.disabled, "With the gold back, a suggestion fills a legal army again")
    screen.ready_button.pressed.emit()
    await process_frame
    check(screen.phase == "handover" and screen.page.get_node_or_null("Slots") == null and screen.rows_box == null, "Player 1's army is off the screen at the hand-over")
    screen.page.get_node("Continue").pressed.emit()
    await process_frame
    check(screen.phase == "build" and screen.building == 1, "Player 2 builds after the hand-over")
    check(screen.army_json(screen.armies[1]).is_empty() and "PLAYER 2" in screen.page.get_node("Heading").text, "Player 2 starts from empty slots under their own heading")
    await _check_path_text(5)
    await _fill(3, {"class": "symmachy_booster"}, 1)
    var spearmen: int = await _afford(1, "levy_spearman", 0.6)
    var archers: int = await _afford(2, "desert_archer", 1.0)
    var second_army := _engine_check(screen.army_json(screen.armies[1]))
    check(second_army.ok and int(second_army.left) >= 0 and not screen.ready_button.disabled, "Player 2's army is legal (%d spearmen, %d archers, %d gold left)" % [spearmen, archers, int(second_army.get("left", -1))])
    screen.ready_button.pressed.emit()
    await process_frame
    check(screen.phase == "battle", "Both armies bought: to the battlefield")
    if screen.phase != "battle": return
    var battle: Control = screen.battle
    await _settled(battle)
    check(battle.state.hotseat and battle.state.control.enemy == "human", "The battle is hotseat")
    # First deployment: behind a cover, and the other army is not shown.
    check(battle._deploying() and battle.state.deploying_side == "player" and battle.handover.visible and "PLAYER 1" in battle._handover_label.text, "Player 1's deployment opens behind a hand-over cover")
    var cover: Rect2 = battle.handover.get_node("Shade").get_global_rect()
    check(cover.grow(1.0).encloses(root.get_visible_rect()), "The cover hides the whole window (%s over %s)" % [str(cover), str(root.get_visible_rect())])
    battle.handover.get_node("Ready").pressed.emit()
    check(not battle.handover.visible, "The cover closes on its button")
    check("not shown" in battle.legend.get_parsed_text(), "The key says the other army is hidden for now")
    var theirs: Array = battle.state.units.filter(func(unit): return unit.side == "enemy")
    check(not theirs.is_empty() and theirs.all(func(unit): return unit.hidden and not battle.board.actors[unit.key].visible), "While Player 1 deploys, Player 2's stacks are not on the board")
    check(battle.initiative.get_children().all(func(node): return not str(node.name).begins_with("Turn_e")), "…nor in the turn-order bar")
    check("PLAYER 1 DEPLOYS" in battle.turn_label.text, "The turn line says who deploys: '%s'" % battle.turn_label.text)
    var wrong: Dictionary = JSON.parse_string(battle.bridge.act("deploy_done", 0, 0, "enemy"))
    check(not wrong.ok, "Player 2 cannot end Player 1's deployment (%s)" % str(wrong.get("error", "")))
    var mover: Dictionary = battle.state.units.filter(func(unit): return unit.side == "player")[0]
    var spot: Array = battle.state.deploy_zone.filter(func(cell): return battle._unit_at(cell).is_empty() and battle._obstacle_at(cell).is_empty())[0]
    _click(battle.board, battle.board.cell_point(mover.cell))
    _click(battle.board, battle.board.cell_point(spot))
    await _settled(battle)
    check(battle.units[mover.key].cell == spot, "Player 1 places a stack")
    battle.begin_button.pressed.emit()
    await _settled(battle)
    # Second deployment.
    check(battle._deploying() and battle.state.deploying_side == "enemy" and battle.handover.visible and "PLAYER 2" in battle._handover_label.text, "Then Player 2's deployment opens behind the cover")
    var ours: Array = battle.state.units.filter(func(unit): return unit.side == "player")
    check(ours.all(func(unit): return unit.hidden and not battle.board.actors[unit.key].visible), "While Player 2 deploys, Player 1's placement is not shown")
    var enter := InputEventKey.new()
    enter.keycode = KEY_ENTER
    enter.pressed = true
    root.push_input(enter, true)
    await process_frame
    check(not battle.handover.visible and battle._deploying(), "Enter closes the cover without ending the deployment")
    mover = battle.state.units.filter(func(unit): return unit.side == "enemy")[0]
    spot = battle.state.deploy_zone.filter(func(cell): return battle._unit_at(cell).is_empty() and battle._obstacle_at(cell).is_empty())[0]
    _click(battle.board, battle.board.cell_point(mover.cell))
    _click(battle.board, battle.board.cell_point(spot))
    await _settled(battle)
    check(battle.units[mover.key].cell == spot, "Player 2 places a stack in their own zone")
    battle.begin_button.pressed.emit()
    await _human(battle)
    check(not battle._deploying() and battle.state.result == "ongoing" and not battle.handover.visible, "Both deployed: the battle begins")
    check(battle.state.units.all(func(unit): return not unit.hidden), "Every stack is on the board once the battle starts")
    # Orders by side: both players get turns, the wrong side is refused, the right side obeyed.
    var ordered := {}
    for turn in 40:
        if battle.state.result != "ongoing" or ordered.size() == 2: break
        var side: String = battle.state.actions_side
        var other := "enemy" if side == "player" else "player"
        check(battle.state.human_turn and side == battle.state.active_side, "A human orders the active stack")
        check(("%s'S TURN" % battle.side_names[side].to_upper()) in battle.turn_label.text, "The turn line names whose turn it is: '%s'" % battle.turn_label.text)
        var refused: Dictionary = JSON.parse_string(battle.bridge.act("defend", 0, 0, other))
        check(not refused.ok and "turn" in str(refused.get("error", "")), "An order from the wrong side is refused: '%s'" % str(refused.get("error", "")))
        var active: String = battle.state.active
        if side == "enemy" and not battle.state.reachable.is_empty():
            # Player 2 moves with a real click: the right-hand army takes orders too.
            var to: Array = battle.state.reachable[0]
            _click(battle.board, battle.board.cell_point(to))
            check(battle.busy, "Player 2's click moves their stack")
            await _human(battle)
            check(battle.units[active].cell == to, "…to the hex clicked")
        else:
            battle.defend.pressed.emit()
            check(battle.busy, "The side whose turn it is gives an order through the screen")
            await _human(battle)
        ordered[side] = true
    check(ordered.size() == 2, "Both players ordered a stack")
    # Auto-battle is per side: on for the side whose turn it is, through the engine.
    if battle.state.result == "ongoing":
        var side: String = battle.state.actions_side
        check(battle.side_names[side] in battle.auto_button.text, "The auto-battle tick names the side it applies to: '%s'" % battle.auto_button.text)
        battle.auto_button.button_pressed = true
        check(bool(battle.state.auto[side]) and not bool(battle.state.auto["enemy" if side == "player" else "player"]), "Auto-battle is switched on for that side only")
        await _human(battle)
        check(battle.state.result != "ongoing" or battle.state.actions_side != side, "The AI plays that side's stacks; the other player still orders theirs")
    # The side whose turn it is concedes.
    if battle.state.result == "ongoing":
        var quitter: String = battle.state.actions_side
        await _concede(battle)
        check(battle.state.result != "ongoing" and battle.state.conceded == quitter and battle.state.battle.winner != quitter, "The side whose turn it is concedes; the other wins (%s conceded)" % quitter)
    var final: Dictionary = battle.state.duplicate(true)
    battle.return_button.pressed.emit()
    await process_frame
    await process_frame
    check(screen.phase == "result", "The hotseat battle ends on the result screen")
    _check_result(final)
    check(screen.page.get_node("Swap").text == "Swap sides", "With two players the swap button swaps sides")
    screen.page.get_node("MainMenu").pressed.emit()
    await process_frame
    await process_frame
    check(game.skirmish_screen() == null and is_instance_valid(game._menu_layer), "Main menu on the result screen returns to the main menu")

## What abilities do on the combat screen, each through its button and its clicks
## (the control redesign, docs/special_characters.md): an enemy hooked closer by a
## shot, an enemy dragged out and dazed, an enemy driven back by a strike that
## steps into its place, a friend moved to a hex of the caster's choosing without
## ending the caster's turn; then trees raised on open ground, an enemy slowed and
## one weakened by shots, an enemy pinned (immobilized). Two-human battles, so every
## stack waits for its order. Ids are the paths of data/sc_classes.json.
func _initiative_openers() -> void:
    var seen := {}
    for value in range(1, 11):
        var battle: Control = load("res://scripts/combat.gd").new()
        root.add_child(battle)
        battle.animation_speed = 0.05
        battle.side_names = {"player": "Player 1", "enemy": "The AI"}
        var army := [{"id": "woad_runner", "count": 12}]
        var options := {"layout": "field", "seed": value, "control": {"player": "human", "enemy": "ai"}}
        check(battle.begin_skirmish(army, army, options, "Initiative"), "Mirror match starts")
        await _settled(battle)
        var side: String = battle.state.active_side
        var preview := "FIRST   AI" if side == "enemy" else "FIRST   You"
        check(battle.order_caption.text.begins_with(preview), "Deployment previews the actual opener")
        battle.give_orders()
        await _settled(battle)
        check(battle.state.active_side == side, "Deployment preserves the rolled opener")
        var label := "THE AI'S TURN" if side == "enemy" else "YOUR TURN"
        check(label in battle.turn_label.text, "Acting side visible after deployment")
        if side == "enemy":
            await _human(battle)
            check("YOUR TURN" in battle.turn_label.text and battle.state.initiative[0].acted, "AI acts before handing over")
        seen[side] = true
        battle.queue_free()
        await process_frame
        if seen.size() == 2: break
    check(seen.size() == 2, "Both humans and AI can win initiative")

func _effects() -> void:
    game.queue_free()   # the main menu would take the clicks
    await process_frame
    var battle: Control = load("res://scripts/combat.gd").new()
    root.add_child(battle)
    await process_frame
    battle.animation_speed = 0.02
    battle.side_names = {"player": "Player 1", "enemy": "Player 2"}
    var runners := {"id": "woad_runner", "count": 12}
    var hooker := {"class": "cruth_displacer", "level": 2, "branches": ["drag_out"]}
    var grower := {"class": "cruth_changer", "level": 2, "branches": ["grove"]}
    var pinner := {"class": "symmachy_changer", "level": 2, "branches": ["stakes"]}
    var spears := {"id": "levy_spearman", "count": 30}
    var second := [spears, {"id": "desert_archer", "count": 4},
        {"class": "symmachy_displacer", "level": 2, "branches": ["close_ranks"]}]
    check(battle.begin_skirmish([runners, hooker], second, {"layout": "field", "seed": 3, "control": {"player": "human", "enemy": "human"}}, "Effects"), "A skirmish starts straight on the combat screen")
    await _settled(battle)
    for side in 2:
        battle.close_handover()
        battle.begin_button.pressed.emit()
        await _settled(battle)
    check(not battle._deploying() and battle.state.result == "ongoing", "Both sides finish placement")
    var done := {}
    await _use_abilities(battle, ["hook", "drag_out", "othismos", "close_ranks"], done, 80)
    check(done.get("hook", {}).get("moved", false), "A shot hooked an enemy closer through its button (%s)" % str(done.get("hook", {})))
    check(done.get("drag_out", {}).get("moved", false) and done.get("drag_out", {}).get("condition", false), "An enemy was dragged out and dazed through its button (%s)" % str(done.get("drag_out", {})))
    check(done.get("othismos", {}).get("moved", false), "A strike drove an enemy back through its button (%s)" % str(done.get("othismos", {})))
    check(done.get("close_ranks", {}).get("moved", false) and done.get("close_ranks", {}).get("status", false) and done.get("close_ranks", {}).get("free", false), "A friend was moved to a chosen hex, kept its status, and the caster still acted (%s)" % str(done.get("close_ranks", {})))
    battle.queue_free()
    await process_frame
    # Obstacles raised by ability, and conditions from shots and stakes.
    battle = load("res://scripts/combat.gd").new()
    root.add_child(battle)
    await process_frame
    battle.animation_speed = 0.02
    battle.side_names = {"player": "Player 1", "enemy": "Player 2"}
    check(battle.begin_skirmish([runners, grower], [spears, pinner], {"layout": "field", "seed": 5, "control": {"player": "human", "enemy": "human"}}, "Obstacles"), "A second skirmish starts for the obstacle and condition abilities")
    await _settled(battle)
    for side in 2:
        battle.close_handover()
        battle.begin_button.pressed.emit()
        await _settled(battle)
    done = {}
    await _use_abilities(battle, ["call_grove", "thorn_lash", "sling_stone", "pinning_stakes"], done, 60)
    check(done.has("call_grove"), "Obstacles were raised through an ability button")
    check(done.get("call_grove", {}).get("exact", false), "…on open ground, so every obstacle the data promises was counted (%s)" % str(done.get("call_grove", {})))
    for id in ["thorn_lash", "sling_stone", "pinning_stakes"]:
        check(done.get(id, {}).get("condition", false), "%s left its condition on the enemy, with its badge (%s)" % [id, str(done.get(id, {}))])
    battle.queue_free()
    await process_frame
    # Binding Thread (a campaign companion's) is one more button on the same path.
    battle = load("res://scripts/combat.gd").new()
    root.add_child(battle)
    await process_frame
    battle.animation_speed = 0.02
    check(battle.begin([{"id": "levy_spearman", "count": 30}, {"id": "woad_runner", "count": 8}, {"id": "cruth_slinger", "count": 4}, {"id": "ushari", "count": 1, "level": 1, "companion": true}],
        {"guards": [{"id": "skeleton_warrior", "count": 12}], "seed": 2}, "Thread"), "A campaign battle with Ushari starts")
    await _settled(battle)
    check("Your army" in battle.order_caption.text or "your army" in battle.order_caption.text, "A campaign battle's caption says who holds ties too: '%s'" % battle.order_caption.text)
    battle.begin_button.pressed.emit()
    await _human(battle)
    # A campaign battle: the companion's aura puts chips on the stacks round her, each on its own hex.
    check(_check_chips(battle, "Campaign battle") >= 1, "In a campaign battle the stacks inside a companion's aura carry chips")
    var witch: Dictionary = battle.state.units.filter(func(unit): return unit.id == "ushari")[0]
    check(battle.board.actors[witch.key].get_node_or_null("Sprite") != null and battle.board.actors[witch.key].get_node("Count").get_theme_color("font_color").is_equal_approx(Board.COMPANION_COLOR), "A campaign companion keeps her picture and her gold")
    var cast := false
    for turn in 30:
        await _human(battle)
        if battle.state.result != "ongoing" or cast: break
        var ready: Array = battle.ability_buttons().filter(func(button): return not button.disabled)
        if ready.is_empty():
            check(battle.issue("defend"), "Stacks hold until the enemy is in range")
            await _settled(battle)
            var held: Array = battle.state.units.filter(func(unit): return unit.defending and int(unit.count) > 0)
            if not held.is_empty(): check("D+" in battle.board.chip_texts(held[0].key), "A defending stack carries the defence chip")
            continue
        var thread: Dictionary = battle._active_ability(ready[0].get_meta("ability"))
        check(str(thread.id) == "binding_thread" and str(thread.name) in ready[0].text, "Ushari's Binding Thread is a generic ability button")
        var key := InputEventKey.new()   # C, its old key, presses the first ability
        key.keycode = KEY_C
        key.pressed = true
        root.push_input(key, true)
        await process_frame
        check(battle.board.ability_mode and battle.board.ability_targets == thread.targets, "C aims it: the engine's targets are lit")
        _click(battle.board, battle.board.cell_point(thread.targets[0]))
        check(battle.busy, "A click on a lit enemy casts it")
        await _settled(battle)
        cast = true
        check(battle.history.any(func(line: String): return "casts " + str(thread.name) in line), "The cast is in the combat log")
        _check_chips(battle, "Campaign battle, after the cast")
    check(cast, "Binding Thread was cast through the generic button path")
    battle.queue_free()
    await process_frame

## Plays a two-human battle turn by turn until every ability in `wanted` (ids) has
## been pressed on its button and aimed with a click, or `turns` run out. What each
## did is checked against the battle state and the log, and against what the staged
## abilities.json says it does at the caster's level; it is recorded in `done[id]`
## as {moved, status, placed, cleared, free, exact}. A stack whose wanted ability
## has nobody in reach walks toward the other army; the rest hold.
func _use_abilities(battle: Control, wanted: Array, done: Dictionary, turns: int) -> void:
    for turn in turns:
        if battle.state.result != "ongoing" or wanted.all(func(id): return done.has(id)): return
        await _human(battle)
        if battle.state.result != "ongoing": return
        var acted := false
        for button in battle.ability_buttons():
            if button.disabled: continue
            var ability: Dictionary = battle._active_ability(button.get_meta("ability"))
            var id := str(ability.id)
            var aiming := str(ability.targeting)
            if id not in wanted or done.has(id) or ability.targets.is_empty() or aiming in ["self", "none"]: continue
            var caster: Dictionary = battle.units[battle.state.active]
            var expected := _expected(id, int(caster.level))
            # A pull is aimed at the farthest stack (room to come), anything else at the nearest
            # (a raised obstacle stays in reach of the ability that removes it).
            var aim: Array = ability.targets[0]
            for cell in ability.targets:
                var nearer: bool = battle._hex_distance(cell, caster.cell) < battle._hex_distance(aim, caster.cell)
                var farther: bool = battle._hex_distance(cell, caster.cell) > battle._hex_distance(aim, caster.cell)
                if farther if int(expected.pull) > 0 else nearer: aim = cell
            # Obstacles: a hex with open ground above and below, so the whole line can stand.
            var open_ground := false
            if int(expected.place) > 0:
                var best: Array = []
                for cell in ability.targets:
                    if not _column_open(battle, cell, int(expected.place) - 1): continue
                    if best.is_empty() or battle._hex_distance(cell, caster.cell) < battle._hex_distance(best, caster.cell): best = cell
                if not best.is_empty():
                    aim = best
                    open_ground = true
            var target: Dictionary = battle._unit_at(aim)
            var from: Array = target.get("cell", [])
            var apart: int = battle._hex_distance(from, caster.cell) if not target.is_empty() else 0
            var had: Array = target.get("statuses", []).map(func(status): return str(status.id))
            var obstacles_before: int = battle.state.obstacles.size()
            var round_before := int(battle.state.round)
            var log_from: int = battle.history.size()
            var record := {"moved": false, "status": false, "condition": false, "placed": 0, "cleared": false, "free": false, "exact": false}
            button.pressed.emit()
            check(battle.board.ability_mode and aim in battle.board.ability_targets, "%s waits for its target, its hexes lit" % str(ability.name))
            # The action strip names the target and cancellation key. Details live beside the board.
            var aiming_line: String = battle.status.get_parsed_text()
            check(str(ability.name).to_upper() in aiming_line and "Esc cancels" in aiming_line and
                ("Choose" in aiming_line or "click to place" in aiming_line),
                "Aiming %s explains the first click and cancellation: '%s'" % [ability.name, aiming_line])
            check(str(ability.description) in button.tooltip_text, "…and the button's tooltip has the whole description")
            _check_lines(battle, "while aiming %s" % str(ability.name))
            battle._cell_hovered(Vector2i(aim[0], aim[1]), true)
            _check_lines(battle, "pointing at a target of %s" % str(ability.name))
            _click(battle.board, battle.board.cell_point(aim))
            if not battle.busy and not battle._ability_step.is_empty():
                # A second click: where an attack strikes from (when there is a choice), or where a slide puts its stack.
                var second: Array = battle.board.ability_targets
                check(battle.board.ability_anchor == aim and not second.is_empty(), "%s: the target is ringed and its second hexes lit" % str(ability.name))
                var instruction := "Choose the landing hex" if battle._ability_step == "to" else "Choose where to strike from"
                check(instruction in battle.status.get_parsed_text() and "Esc goes back" in battle.status.get_parsed_text(), "…and the status line says what the second click is for: '%s'" % battle.status.get_parsed_text())
                var pick: Array = second[0]
                if battle._ability_step == "to":   # a slide: the farthest hex it may go, so the move is plain to see
                    for cell in second:
                        if battle._hex_distance(cell, aim) > battle._hex_distance(pick, aim): pick = cell
                _click(battle.board, battle.board.cell_point(pick))
            check(battle.busy, "A click on a lit hex uses %s" % str(ability.name))
            await _settled(battle)
            acted = true
            var said: Array = battle.history.slice(log_from)
            check(said.any(func(line: String): return "uses " + str(ability.name) in line), "The log records %s" % str(ability.name))
            if not target.is_empty(): target = battle.units[target.key]
            caster = battle.units[caster.key]
            # Pulled or pushed: the stack stands elsewhere, on the caster's line, no farther than the data says.
            var shove := int(expected.pull) + int(expected.push) + int(expected.slide)
            var plain_shove: bool = int(expected.slide) == 0 and expected.attack != "strike" and not expected.step_in   # the caster stood still: distances tell how far
            if shove > 0 and not plain_shove:
                check(not target.is_empty() and target.cell != from, "%s moved the stack it was aimed at" % str(ability.name))
                if not target.is_empty() and target.cell != from:
                    record.moved = true
                    if int(expected.slide) > 0:
                        check(battle._hex_distance(target.cell, from) <= int(expected.slide), "%s put its stack no farther than the %d hexes the data gives" % [str(ability.name), int(expected.slide)])
                    check(battle.board.actors[target.key].position == battle.board.cell_point(target.cell), "…and its figure slid to its new hex")
                    var words: Array = ["own side"] if target.side == caster.side else (["is thrown"] if int(expected.slide) > 0 else (["dragged closer"] if int(expected.pull) > 0 else ["thrown back"]))
                    check(said.any(func(line: String): return str(target.name) in line and words.all(func(word): return word in line)), "The log says how %s moved: %s" % [str(target.name), str(said)])
                    if expected.step_in and said.any(func(line: String): return "steps into the hex" in line):
                        check(caster.cell == from, "%s stepped into the hex its target left" % str(caster.name))
            elif shove > 0:
                check(not target.is_empty() and target.cell != from, "%s moved the stack it was aimed at" % str(ability.name))
                if not target.is_empty() and target.cell != from:
                    record.moved = true
                    var now: int = battle._hex_distance(target.cell, caster.cell)
                    var went: int = apart - now if int(expected.pull) > 0 else now - apart
                    check(went >= 1 and went <= shove, "%s %s its target %d hex(es), at most the %d the data gives" % [str(ability.name), "pulled" if int(expected.pull) > 0 else "pushed", went, shove])
                    check(battle.board.actors[target.key].position == battle.board.cell_point(target.cell), "…and its figure slid to its new hex")
                    var arrived: bool = int(expected.pull) > 0 and now == 1   # pulled all the way to the caster's side: nothing was in the way
                    if went < shove and not arrived: check(said.any(func(line: String): return "stops short" in line), "A stack moved less far than the ability gives is said to stop short: %s" % str(said))
                    if target.side == caster.side:
                        check(aiming == "friend" and said.any(func(line: String): return str(target.name) in line and "own side" in line and str(caster.name) in line), "The log says whose stack was moved and by whom: %s" % str(said))
                    else:
                        var word := "dragged closer" if int(expected.pull) > 0 else "thrown back"
                        check(aiming == "enemy" and said.any(func(line: String): return str(target.name) in line and word in line), "The log says the enemy stack was %s: %s" % [word, str(said)])
            elif not target.is_empty():
                check(target.cell == from, "%s does not move its target" % str(ability.name))
            # A status on the one stack aimed at: the data's numbers, turns left, a chip, the inspector, the log.
            if not expected.status.is_empty():
                var laid: Array = target.get("statuses", []).filter(func(status): return str(status.id) == id and str(status.get("condition", "")).is_empty())
                check(laid.size() == 1 and id not in had, "%s leaves its status on its target (%s)" % [str(ability.name), str(target.get("statuses", []))])
                if laid.size() == 1:
                    record.status = true
                    var status: Dictionary = laid[0]
                    check(int(status.turns) > 0 and int(status.turns) <= int(expected.rounds), "The status is on its target with turns left (%d of %d)" % [int(status.turns), int(expected.rounds)])
                    for field in expected.status:
                        check(int(status.get(field, 0)) == int(expected.status[field]), "%s's status gives %s %+d, as the data says (got %+d)" % [str(ability.name), field, int(expected.status[field]), int(status.get(field, 0))])
                    check(not battle.board.chip_texts(target.key).is_empty(), "The stack under %s carries a chip for it" % str(status.name))
                    battle._cell_hovered(Vector2i(target.cell[0], target.cell[1]), true)
                    check(str(status.name) in battle.inspection.get_parsed_text() and "more turn" in battle.inspection.get_parsed_text(), "The inspector lists the status and its turns left")
                    battle._cell_hovered(Vector2i.ZERO, false)
                    check(said.any(func(line: String): return str(target.name) in line and "is under " + str(status.name) in line), "The log says who is under the status: %s" % str(said))
                    _check_chips(battle, "After " + str(ability.name))
            elif not target.is_empty():
                check(target.get("statuses", []).all(func(status): return str(status.id) != id or not str(status.get("condition", "")).is_empty()), "%s leaves no status the data does not give" % str(ability.name))
            # Conditions: on the stack (the engine), a word badge on its figure (the board), and the log says what each does.
            if not expected.conditions.is_empty() and not target.is_empty() and int(target.count) > 0:
                var held: Array = target.get("conditions", [])
                record.condition = expected.conditions.all(func(name): return name in held)
                check(record.condition, "%s leaves %s on its target (it has %s)" % [str(ability.name), str(expected.conditions), str(held)])
                for name in expected.conditions:
                    check(str(Board.CONDITIONS[name].tag) in battle.board.condition_tags(target.key), "%s's %s badge is on the stack's figure" % [str(ability.name), name])
                    check(said.any(func(line: String): return str(target.name) in line and name.to_upper() in line and str(Board.CONDITIONS[name].rule) in line), "The log says it is %s and what that does: %s" % [name, str(said)])
            if ability.get("encounter", false):
                var spent: Array = caster.ability_list.filter(func(item): return str(item.id) == id and item.get("spent", false))
                check(spent.size() == 1, "%s is spent for the battle once used" % str(ability.name))
            # Obstacles raised: as many as the data gives when the ground was open, each said in the log.
            if int(expected.place) > 0:
                record.placed = battle.state.obstacles.size() - obstacles_before
                record.exact = open_ground
                check(not battle._obstacle_at(aim).is_empty(), "The obstacle %s raised stands on the hex clicked" % str(ability.name))
                if open_ground: check(int(record.placed) == int(expected.place), "%s raised %d obstacles on open ground, as the data says (got %d)" % [str(ability.name), int(expected.place), int(record.placed)])
                else: check(int(record.placed) >= 1 and int(record.placed) <= int(expected.place), "%s raised 1 to %d obstacles (got %d)" % [str(ability.name), int(expected.place), int(record.placed)])
                check(said.filter(func(line: String): return "now stands on the field" in line).size() == int(record.placed), "The log says each obstacle raised: %s" % str(said))
            if expected.clear:
                record.cleared = battle.state.obstacles.size() == obstacles_before - 1 and battle._obstacle_at(aim).is_empty()
                check(record.cleared, "The obstacle %s was aimed at is gone, and only that one" % str(ability.name))
                check(said.any(func(line: String): return str(caster.name) in line and "removes the" in line and str(ability.name) in line), "The log says who removed it and how: %s" % str(said))
            # Rest: the engine's cooldown is running.
            var again: Dictionary = {}
            for item in caster.ability_list:
                if str(item.id) == id: again = item
            if int(ability.cooldown) > 0: check(int(again.get("cooldown_left", 0)) > 0, "%s rests after use" % str(ability.name))
            # Whose turn it is now: the engine's `ends_turn` for the ability decides.
            var still_theirs: bool = battle.state.result == "ongoing" and str(battle.state.active) == str(caster.key) and int(battle.state.round) == round_before
            if ability.get("ends_turn", true):
                check(not still_theirs, "%s ends its user's turn" % str(ability.name))
            else:
                check(still_theirs and battle._human_turn(), "%s does not end its user's turn: %s is still the stack to order" % [str(ability.name), str(caster.name)])
                if int(ability.cooldown) > 0:
                    var same: Array = battle.ability_buttons().filter(func(other): return other.get_meta("ability") == id)
                    check(same.size() == 1 and same[0].disabled, "…its button is shut while it rests")
                if still_theirs:
                    battle.defend.pressed.emit()
                    check(battle.busy, "…and the stack takes an order afterwards (Defend)")
                    await _settled(battle)
                    record.free = battle.state.result != "ongoing" or str(battle.state.active) != str(caster.key) or int(battle.state.round) != round_before
                    check(record.free and battle.history.slice(log_from).any(func(line: String): return str(caster.name) in line and "defend" in line.to_lower()), "…which then ends its turn: %s" % str(battle.history.slice(log_from)))
            done[id] = record
            break
        if acted: continue
        # Nothing to use: a stack whose wanted ability is aimed at a stack walks toward the nearest
        # enemy (next to it only for an ability that reaches no farther); every other stack holds.
        var active: Dictionary = battle.units[battle.state.active]
        var foes: Array = battle.state.units.filter(func(unit): return unit.side != active.side and int(unit.count) > 0)
        var reaching: Array = active.ability_list.filter(func(item): return str(item.id) in wanted and not done.has(str(item.id)) and str(item.targeting) in ["enemy", "friend"])
        var step: Array = []
        if not reaching.is_empty() and not foes.is_empty():
            var keep := 1 if reaching.all(func(item): return int(item.range) == 1) else 2
            var foe: Dictionary = foes[0]
            for other in foes:
                if battle._hex_distance(other.cell, active.cell) < battle._hex_distance(foe.cell, active.cell): foe = other
            var gap: int = battle._hex_distance(active.cell, foe.cell)
            for cell in battle.state.reachable:
                var there: int = battle._hex_distance(cell, foe.cell)
                if there >= keep and there < gap and foes.all(func(other): return battle._hex_distance(cell, other.cell) >= keep):
                    gap = there
                    step = cell
        if not step.is_empty(): check(battle.issue("move", Vector2i(step[0], step[1])), "A character walks into range")
        else: check(battle.issue("defend"), "The other stacks hold")
        await _settled(battle)

## Whether `reach` hexes straight above and below `cell` are on the board and
## empty (no stack, no obstacle): room for a line of obstacles through it.
func _column_open(battle: Control, cell: Array, reach: int) -> bool:
    var board: Array = battle.board.grid_cells()
    for offset in range(-reach, reach + 1):
        var spot: Array = [cell[0] + offset * 0, cell[1] + offset]   # same column: the cells are axial (q, r)
        if not board.any(func(hex): return int(hex[0]) == int(spot[0]) and int(hex[1]) == int(spot[1])): return false
        if not battle._obstacle_at(spot).is_empty(): return false
        if battle.state.units.any(func(unit): return int(unit.count) > 0 and int(unit.cell[0]) == int(spot[0]) and int(unit.cell[1]) == int(spot[1])): return false
    return true

func _scatter(lich := false) -> void:
    var power := "black_sun" if lich else "shatterstone"
    var army := [{"id":"pharaoh_lich","count":1}] if lich else [{"id":"giant_slinger","count":2}]
    var battle: Control = load("res://scripts/combat.gd").new()
    root.add_child(battle)
    await process_frame
    battle.animation_speed = 0.02
    var options := {"layout": "field", "seed": 1, "control": {"player": "human", "enemy": "human"}}
    check(battle.begin_skirmish(army, [{"id":"giant_guard","count":1}], options, "Stonefall"), "The caster enters the field for " + power)
    await _settled(battle)
    for side in 2:
        battle.close_handover()
        battle.begin_button.pressed.emit()
        await _settled(battle)
    battle.close_handover()
    if not battle.units[battle.state.active].player:
        battle.defend.pressed.emit()
        await _settled(battle)
        battle.close_handover()
    var ability: Dictionary = battle._active_ability(power)
    check(ability.get("usable", false), power + " can be used")
    if ability.get("usable", false):
        var aim := [5, 0]
        for button in battle.ability_buttons():
            if button.get_meta("ability") == power: button.pressed.emit()
        battle._cell_hovered(Vector2i(aim[0], aim[1]), true)
        var pattern: Dictionary = battle.board.scatter_preview
        if lich:
            check(pattern.get("faces") == 1 and pattern.cells.size() == 7, "Black Sun has one seven-hex landing")
            check("ALL" in battle.status.get_parsed_text(), "Black Sun warns both sides before casting")
        else:
            check(pattern.get("target", []) == aim and pattern.get("damage") == 14 and pattern.get("splash") == 8, "Hover shows damage for both slingers")
            check(pattern.get("cells", []).any(func(risk): return risk.cell == aim and risk.direct == 6 and risk.splash == 6), "The aim is hit directly on six faces and splashed on six")
            check("50%" in battle.status.get_parsed_text(), "The throw warns about scatter")
        await process_frame
        _click(battle.board, battle.board.cell_point(aim))
        await _settled(battle)
        if lich:
            check(battle.board.zones_at(aim).size() == 1, "The death cloud remains on the board")
            check("all stacks" in battle._zones_at_text(aim), "The cloud warns of friendly damage")
            for side in ["player", "enemy"]:
                check("25 damage" in battle._zones_text(aim, {"side":side}), "The cloud warns " + side)
        else:
            check(battle.history.any(func(line: String): return "Shatterstone" in line and ("scatter" in line or "direct hit" in line)), "The log explains the landing")
        check(battle.board.scatter_preview.is_empty(), "The forecast clears after the throw")
    battle.queue_free()
    await process_frame

## Spend both powers on successive turns, then try the same targets again.
func _caller_powers() -> void:
    var battle: Control = load("res://scripts/combat.gd").new()
    root.add_child(battle)
    await process_frame
    battle.animation_speed = 0.02
    var options := {"layout": "field", "seed": 1, "control": {"player": "human", "enemy": "human"}}
    check(battle.begin_skirmish([{"id":"vein_caller","count":3}], [{"id":"giant_guard","count":10}], options, "Caller"), "Caller enters battle")
    await _settled(battle)
    for side in 2:
        battle.close_handover()
        battle.begin_button.pressed.emit()
        await _settled(battle)
    var casts := {}
    for power in ["spore_burst", "blight", ""]:
        battle.close_handover()
        if not battle.units[battle.state.active].player:
            battle.defend.pressed.emit()
            await _settled(battle)
            battle.close_handover()
        check(battle.units[battle.state.active].id == "vein_caller", "Same caller acts again")
        for id in casts:
            var used: Dictionary = battle._active_ability(id)
            check(used.get("spent", false) and not used.usable and used.targets.is_empty(), id + " stays spent")
            check(not battle.press_ability(id), id + " cannot be selected again")
            check(not battle.use_ability(id, casts[id]), id + " cannot be recast via a direct order")
        if power.is_empty(): break
        var ability: Dictionary = battle._active_ability(power)
        check(ability.get("usable", false), power + " has its own use")
        if not ability.get("usable", false): break
        var target: Array = ability.targets[0]
        casts[power] = Vector2i(target[0], target[1])
        check(battle.press_ability(power) and battle.use_ability(power, casts[power]), power + " casts once")
        await _settled(battle)
    battle.queue_free()
    await process_frame

func _venom() -> void:
    var battle: Control = load("res://scripts/combat.gd").new()
    root.add_child(battle)
    await process_frame
    battle.animation_speed = 0.02
    var options := {"layout": "field", "seed": 1, "control": {"player": "human", "enemy": "human"}}
    check(battle.begin_skirmish([{"id":"scorpion_rider","count":3}], [{"id":"giant_guard","count":1}], options, "Venom"), "The rider enters the field")
    await _settled(battle)
    for side in 2:
        battle.close_handover()
        battle.begin_button.pressed.emit()
        await _settled(battle)
    battle.close_handover()
    var rider: String = battle.state.active
    var aim: Array = battle.units[rider].cell
    battle.press_ability("venom_gas")
    battle._cell_hovered(Vector2i(aim[0], aim[1]), true)
    check("Allies at risk" in battle.status.get_parsed_text(), "Venom warns before exposing the caster")
    _click(battle.board, battle.board.cell_point(aim))
    await _settled(battle)
    for turn in 3:
        battle.close_handover()
        battle.defend.pressed.emit()
        await _settled(battle)
    check(battle.board.zones_at(aim).is_empty(), "The gas has dispersed")
    check("POISON" in battle.board.condition_tags(rider), "The poison remains visible")
    check(battle.history.any(func(line: String): return "Poison hits" in line), "The log attributes lingering damage to poison")
    battle.queue_free()
    await process_frame
