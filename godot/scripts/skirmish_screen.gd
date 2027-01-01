extends Control
## Full crews and playtest fixtures go straight to deployment. Custom armies
## use the gold builder. All three support the AI or two players on one screen.
## Every rule is the engine's (UmmCombat): skirmish_catalog says what may be
## bought, skirmish_check prices an army and says why it may not be fielded,
## skirmish_start begins the battle. This screen computes no price, no army
## limit and no legality: it shows what those calls answer. A ready-made army
## (the AI's, or "Suggest an army") is the engine's too: skirmish_suggest.
##
## finished({"action": "menu"}) returns to the main menu.

signal finished(result: Dictionary)

const Notebook = preload("res://scripts/playtest_series.gd")
var _book: Notebook
var playtest_root := "user://playtests"
var _playing_series := false
var _questions := {}
var _notes: TextEdit
var _message: Label

const CombatView = preload("res://scripts/combat.gd")
const Board = preload("res://scripts/combat_board.gd")
const TEXT := Color("e8d8b3")
const DIM := Color("a8977a")
const GOLD := Color("f7d580")
const BAD := Color("ff9f86")
const GOOD := Color("9fd4b4")
const DEFAULT_LAYOUT := "skirmish_13x7"
const DEFAULT_BUDGET := 3500
## Each side keeps one colour from the battle to the result screen (the combat screen's).
const SIDE_COLOURS := {"player": CombatView.FRIEND, "enemy": CombatView.FOE}
## Two words the stat lines use, said once where they first appear.
const SPEED_HELP := "Speed sets the turn order (higher acts sooner); Moves is how many hexes a stack walks in a turn."

## Where the rules data lives (a smoke test may point this at a fixture copy).
var data_dir := "res://content/data"
## A fixed battle seed (tests); below 0 the engine picks its own.
var battle_seed := -1
## Animation speed handed to the combat screen (tests run it fast).
var animation_speed := 1.0
## Ready-made armies: every request takes a fresh seed. Below 0 it is drawn at
## random; a test sets a base and each request counts up from it.
var suggest_seed := -1
## The last ready-made army as the engine gave it: {ok, army, cost, left, error, seed, faction}.
var last_suggestion: Dictionary = {}
var _suggest_requests := 0
## Why no army could be suggested (shown under the slots until something changes).
var _suggest_error := ""
var bridge: RefCounted
var catalog: Dictionary = {}
## "setup" | "arena" | "schedule" | "build" | "handover" | "battle" | "result" | "review" | "error"
var phase := ""
var factions: Array = []   # [first army's, second army's]
var _before_arena: Dictionary = {}
var _arena_data: Dictionary = {}
var _full_crew := false
var _crew_factions := ["below", "giantkin"]
var _crew_layout := "field"
var _crew_seed := 0  # Zero selects fresh dice for each new matchup.
var opponent := "ai"                             # "ai" | "human"
var layout := DEFAULT_LAYOUT
var budget := DEFAULT_BUDGET
## Each army as its slot rows: {} (empty), {"id", "count"} or {"class", "level", "branches"}.
var armies: Array = [[], []]
var building := 0          # whose army is on screen: 0 = first, 1 = second
var swap_sides := false    # the first army starts in the enemy zone
var battle: Control
## The engine's last answer for the army on screen: {ok, cost, left, error}.
var last_check: Dictionary = {}
## The finished battle's state (state.battle.sides is what the result shows).
var result: Dictionary = {}
var page: Control
var ready_button: Button
var total_label: Label
var error_label: Label
var detail: RichTextLabel
var rows_box: VBoxContainer
var _focus_slot := -1
var _row_costs: Array = []
var _rebuild_queued := false
var _ai_bought := false    # the second army is the AI's own purchase, not a player's

func _ready() -> void:
    set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
    mouse_filter = Control.MOUSE_FILTER_STOP
    var background := ColorRect.new()
    background.color = Color("191610")
    background.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
    background.mouse_filter = Control.MOUSE_FILTER_IGNORE
    add_child(background)
    page = Control.new()
    page.name = "Page"
    page.size = Vector2(1280, 800)
    add_child(page)
    get_viewport().size_changed.connect(_resize)
    _resize()
    if not ClassDB.class_exists("UmmCombat"):
        _show_error("The battle rules are missing from this build (UmmCombat). Run ./scripts/run_godot.sh once, then start the game again.")
        return
    bridge = ClassDB.instantiate("UmmCombat")
    var reply: Variant = JSON.parse_string(bridge.skirmish_catalog(_dir()))
    if not reply is Dictionary or not reply.get("ok", false):
        _show_error("The skirmish data could not be read: %s\nRun ./scripts/run_godot.sh to stage the data files, then start the game again." % str(reply.get("error", "unknown error") if reply is Dictionary else "no answer"))
        return
    catalog = reply
    var offered := _offered_factions()
    if offered.size() < 1 or _layouts().is_empty():
        _show_error("The skirmish data has no faction or no even battlefield to offer. Run ./scripts/run_godot.sh to stage the data files.")
        return
    factions = [offered[0].id, offered[mini(1, offered.size() - 1)].id]
    if not _layouts().any(func(entry): return entry.id == layout): layout = str(_layouts()[0].id)
    var budgets: Array = catalog.get("budgets", [])
    if not budgets.is_empty() and not budgets.any(func(value): return int(value) == budget): budget = int(budgets[0])
    armies = [_empty_army(), _empty_army()]
    var path := data_dir.path_join("arena.json")
    if FileAccess.file_exists(path):
        var data: Variant = JSON.parse_string(FileAccess.get_file_as_string(path))
        if data is Dictionary:
            _arena_data = data
            _full_crew = data.has("alpha_characters")
            _crew_layout = str(data.get("alpha_default_layout", "field"))
    show_setup()

func _dir() -> String:
    return ProjectSettings.globalize_path(data_dir)

func _resize() -> void:
    var viewport_size := get_viewport_rect().size
    page.scale = Vector2.ONE * minf(viewport_size.x / 1280.0, viewport_size.y / 800.0)
    page.position = (viewport_size - page.size * page.scale) / 2.0

# ── Catalogue ─────────────────────────────────────────────────────────────────

func _offered_factions() -> Array:
    return catalog.get("factions", [])

## Only battlefields the engine measured as even for both sides.
func _layouts() -> Array:
    return catalog.get("layouts", []).filter(func(entry): return entry.get("symmetric", false))

func _faction(id: String) -> Dictionary:
    for faction in catalog.get("factions", []):
        if str(faction.id) == id: return faction
    return {}

func _unit(faction: Dictionary, id: String) -> Dictionary:
    for unit in faction.get("units", []):
        if str(unit.id) == id: return unit
    return {}

func _class(faction: Dictionary, id: String) -> Dictionary:
    for entry in faction.get("classes", []):
        if str(entry.id) == id: return entry
    return {}

func _slots() -> int:
    return int(catalog.get("rule", {}).get("slots", 7))

func _empty_army() -> Array:
    var out: Array = []
    for i in _slots(): out.append({})
    return out

## A battlefield's name and its size, once: the data's display name when it has
## one, else its id made readable ("skirmish_13x7" -> "Skirmish  ·  13 × 7 hexes").
func _layout_name(entry: Dictionary) -> String:
    var id := str(entry.get("id", ""))
    var width := int(entry.get("width", 0))
    var height := int(entry.get("height", 0))
    var measure := "%d × %d hexes" % [width, height]
    var title := str(entry.get("name", id))
    if title == id or title.is_empty():
        title = id.replace("%dx%d" % [width, height], "").replace("_", " ").strip_edges().capitalize()
    if title.is_empty(): return measure
    var says_size: bool = ("%dx%d" % [width, height]) in title.to_lower().replace(" ", "").replace("×", "x")
    return title if says_size else "%s  ·  %s" % [title, measure]

# ── What each side is called ──────────────────────────────────────────────────

## Who bought army `index` (0 = first, 1 = second).
func owner_name(index: int) -> String:
    if index == 0: return "Player 1"
    return "Player 2" if opponent == "human" else "The AI"

## Which army (0 | 1) fights on `side` ("player" | "enemy") with the sides as they are now.
func army_on(side: String) -> int:
    return (1 if side == "player" else 0) if swap_sides else (0 if side == "player" else 1)

## Who commands `side`. With two players each keeps the army they bought; against
## the AI the human always commands the player side (the AI plays the other).
func commander_name(side: String) -> String:
    if opponent == "human": return owner_name(army_on(side))
    return "Player 1" if side == "player" else "The AI"

# ── Armies ────────────────────────────────────────────────────────────────────

## The army JSON the bridge takes: the filled slots, in order.
func army_json(slots: Array) -> Array:
    var out: Array = []
    for slot in slots:
        if slot.has("id"): out.append({"id": slot.id, "count": int(slot.count)})
        elif slot.has("class"): out.append({"class": slot["class"], "level": int(slot.level), "branches": slot.get("branches", []).duplicate()})
    return out

## The engine's verdict on an army for this skirmish's gold: {ok, cost, left, error}.
func check_army(slots: Array) -> Dictionary:
    var reply: Variant = JSON.parse_string(bridge.skirmish_check(_dir(), JSON.stringify(army_json(slots)), budget))
    if reply is Dictionary: return reply
    return {"ok": false, "cost": 0, "left": budget, "error": "The battle rules gave no answer."}

func set_slot_empty(slot: int) -> void:
    armies[building][slot] = {}
    _slot_changed(slot, true)

func set_slot_unit(slot: int, unit_id: String) -> void:
    var before: Dictionary = armies[building][slot]
    armies[building][slot] = {"id": unit_id, "count": int(before.get("count", 1)) if before.has("id") else 1}
    _slot_changed(slot, true)

func set_slot_class(slot: int, class_id: String) -> void:
    armies[building][slot] = {"class": class_id, "level": 1, "branches": []}
    _slot_changed(slot, true)

func set_count(slot: int, count: int) -> void:
    if not armies[building][slot].has("id"): return
    armies[building][slot].count = maxi(1, count)
    _slot_changed(slot, false)

func set_level(slot: int, level: int) -> void:
    var entry: Dictionary = armies[building][slot]
    if not entry.has("class"): return
    entry.level = maxi(1, level)
    _prune_branches(entry)
    _slot_changed(slot, true)

## Picks one of the two options of a choice in the class's tree.
func choose_branch(slot: int, option_id: String) -> void:
    var entry: Dictionary = armies[building][slot]
    if not entry.has("class"): return
    for node in _open_choices(entry):
        var ids: Array = node.choice.map(func(option): return str(option.id))
        if option_id in ids:
            entry.branches = entry.branches.filter(func(id): return id not in ids)
            entry.branches.append(option_id)
    _prune_branches(entry)
    _slot_changed(slot, true)

## The choices of a class character's tree that its level has reached (and whose
## earlier branch, if they need one, was taken): the catalogue's tree, read as written.
func _open_choices(entry: Dictionary) -> Array:
    var out: Array = []
    var definition := _class(_faction(factions[building]), str(entry.get("class", "")))
    for node in definition.get("tree", []):
        if node.get("choice", []).is_empty() or int(node.get("level", 1)) > int(entry.get("level", 1)): continue
        var requires := str(node.get("requires", ""))
        if requires.is_empty() or requires in entry.get("branches", []): out.append(node)
    return out

func _prune_branches(entry: Dictionary) -> void:
    var kept: Array = []
    var changed := true
    var all: Array = entry.get("branches", []).duplicate()
    entry.branches = kept
    while changed:   # a later choice may depend on an earlier branch
        changed = false
        for node in _open_choices(entry):
            for option in node.choice:
                if str(option.id) in all and str(option.id) not in kept:
                    kept.append(str(option.id))
                    changed = true

func _slot_changed(slot: int, structure: bool) -> void:
    _focus_slot = slot
    _suggest_error = ""
    if phase != "build": return
    if structure: _queue_rebuild()
    else:
        var stepper: SpinBox = rows_box.get_node_or_null("Slot%d/Line/Count" % (slot + 1)) if rows_box != null else null
        if stepper != null and not _rebuild_queued: stepper.set_value_no_signal(int(armies[building][slot].get("count", 1)))
        _update_costs()

## A ready-made army for `faction_id` and the current gold, from the engine
## (UmmCombat.skirmish_suggest): its reply {ok, army, cost, left, error}, plus
## the seed asked with. Every request takes a fresh seed, so the AI's army and
## each press of "Suggest an army" differ. Nothing here chooses or prices a piece.
func suggest(faction_id: String) -> Dictionary:
    var seed_value: int = (suggest_seed + _suggest_requests) if suggest_seed >= 0 else int(randi() % 2147483647)
    _suggest_requests += 1
    var reply: Variant = JSON.parse_string(bridge.skirmish_suggest(_dir(), faction_id, budget, seed_value))
    if not reply is Dictionary: reply = {"ok": false, "army": [], "error": "The battle rules gave no answer."}
    reply["seed"] = seed_value
    reply["faction"] = faction_id
    last_suggestion = reply
    return reply

## The engine's army JSON as slot rows, padded with empty slots to the slot count.
func slots_from(army: Array) -> Array:
    var out: Array = []
    for piece in army:
        if out.size() >= _slots(): break
        if piece.has("class"): out.append({"class": str(piece["class"]), "level": int(piece.get("level", 1)), "branches": piece.get("branches", []).duplicate()})
        elif piece.has("id"): out.append({"id": str(piece.id), "count": int(piece.get("count", 1))})
    while out.size() < _slots(): out.append({})
    return out

# ── Pages ─────────────────────────────────────────────────────────────────────

func _clear() -> void:
    for child in page.get_children():
        page.remove_child(child)
        child.queue_free()
    ready_button = null
    total_label = null
    error_label = null
    detail = null
    rows_box = null

func _label(text: String, at: Vector2, dimensions: Vector2, font_size: int, colour := TEXT) -> Label:
    var label := Label.new()
    label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART   # before the text: an unwrapped line would widen the label past its box
    label.text = text
    label.position = at
    label.size = dimensions
    label.add_theme_font_size_override("font_size", font_size)
    label.add_theme_color_override("font_color", colour)
    page.add_child(label)
    return label

func _button(text: String, at: Vector2, dimensions: Vector2, action: Callable, node_name := "") -> Button:
    var button := Button.new()
    button.text = text
    button.position = at
    button.size = dimensions
    if not node_name.is_empty(): button.name = node_name
    button.pressed.connect(action)
    page.add_child(button)
    return button

## Keyboard focus for a page's main button, once it is laid out (and only if the page is still up).
func _focus_later(button: Button) -> void:
    (func():
        if is_instance_valid(button) and button.is_inside_tree(): button.grab_focus()).call_deferred()

func _panel(rect: Rect2) -> void:
    var panel := Panel.new()
    panel.position = rect.position
    panel.size = rect.size
    panel.mouse_filter = Control.MOUSE_FILTER_IGNORE
    var style := StyleBoxFlat.new()
    style.bg_color = Color("211c14")
    style.border_color = Color("665032")
    style.set_border_width_all(1)
    panel.add_theme_stylebox_override("panel", style)
    page.add_child(panel)

func _show_error(message: String) -> void:
    phase = "error"
    _clear()
    _label("BATTLE SKIRMISH", Vector2(40, 24), Vector2(1200, 44), 30, GOLD)
    var note := _label(message, Vector2(190, 260), Vector2(900, 160), 18, BAD)
    note.name = "Problem"
    _button("Main menu", Vector2(540, 460), Vector2(200, 48), func(): finished.emit({"action": "menu"}), "MainMenu")

# ── Setup ─────────────────────────────────────────────────────────────────────

func show_setup() -> void:
    _restore_setup()
    _setup_controls()

func _restore_setup() -> void:
    _playing_series = false
    if not _before_arena.is_empty():
        factions = _before_arena.factions
        armies = _before_arena.armies
        layout = _before_arena.layout
        budget = _before_arena.budget
        battle_seed = _before_arena.seed
        swap_sides = _before_arena.swap
        _before_arena.clear()

func _setup_controls() -> void:
    phase = "setup"
    _clear()
    var selected := _crew_factions if _full_crew else factions
    var title := "ALPHA  ·  FULL CREWS" if _full_crew else "BATTLE SKIRMISH  ·  CUSTOM ARMIES"
    _label(title, Vector2(190, 24), Vector2(900, 44), 30, GOLD)
    var intro := "Five troop stacks and two level 4 characters per side. Both characters follow their first skill path. Choose your matchup and deploy." if _full_crew else "Each side buys an army with the same gold, then deploys for battle."
    _label(intro, Vector2(190, 72), Vector2(900, 60), 16, DIM)
    _panel(Rect2(190, 140, 900, 405))
    var grid := GridContainer.new()
    grid.name = "Form"
    grid.columns = 2
    grid.position = Vector2(230, 170)
    grid.size = Vector2(820, 300)
    grid.add_theme_constant_override("h_separation", 24)
    grid.add_theme_constant_override("v_separation", 18)
    page.add_child(grid)
    var offered := _offered_factions()
    for index in 2:
        var pick := _form_option(grid, "Faction%d" % (index + 1), "Player 1's army" if index == 0 else "The opposing army")
        for faction in offered:
            pick.add_item(str(faction.name))
            pick.set_item_metadata(pick.item_count - 1, str(faction.id))
            pick.set_item_tooltip(pick.item_count - 1, str(faction.job))
            if str(faction.id) == selected[index]: pick.select(pick.item_count - 1)
        pick.item_selected.connect(func(item: int): set_faction(index, str(pick.get_item_metadata(item))))
    var who := _form_option(grid, "Opponent", "Who commands the opposing army")
    for entry in [["The AI", "ai"], ["A second player, on this screen (hotseat)", "human"]]:
        who.add_item(entry[0])
        who.set_item_metadata(who.item_count - 1, entry[1])
        if entry[1] == opponent: who.select(who.item_count - 1)
    who.item_selected.connect(func(item: int): set_opponent(str(who.get_item_metadata(item))))
    var field := _form_option(grid, "Layout", "Battlefield")
    for entry in _layouts():
        if _full_crew and entry.id not in _arena_data.layouts and entry.id != _arena_data.get("alpha_default_layout"): continue
        field.add_item(_layout_name(entry))
        field.set_item_metadata(field.item_count - 1, str(entry.id))
        if str(entry.id) == (_crew_layout if _full_crew else layout): field.select(field.item_count - 1)
    if _full_crew:
        field.item_selected.connect(func(item: int): _crew_layout = str(field.get_item_metadata(item)))
        var seed_pick := _form_option(grid, "Seed", "Battle seed")
        seed_pick.add_item("Random · fresh rolls")
        seed_pick.set_item_metadata(0, 0)
        for value in range(1, 11):
            seed_pick.add_item("Seed %d" % value)
            seed_pick.set_item_metadata(value, value)
        seed_pick.select(_crew_seed)
        seed_pick.item_selected.connect(func(item: int): _crew_seed = int(seed_pick.get_item_metadata(item)))
    else:
        field.item_selected.connect(func(item: int): layout = str(field.get_item_metadata(item)))
        var purse := _form_option(grid, "Budget", "Gold for each side")
        for value in catalog.get("budgets", []):
            purse.add_item("%d gold" % int(value))
            purse.set_item_metadata(purse.item_count - 1, int(value))
            if int(value) == budget: purse.select(purse.item_count - 1)
        purse.item_selected.connect(func(item: int): budget = int(purse.get_item_metadata(item)))
    _label("", Vector2(230, 460), Vector2(820, 54), 16).name = "Jobs"
    var next := _label("", Vector2(230, 505), Vector2(820, 32), 15, DIM)
    next.name = "Next"
    _setup_note()
    var go := _button("Deploy full crews  →" if _full_crew else "Buy the armies  →", Vector2(650, 570), Vector2(300, 52),
        _start_full_crew if _full_crew else show_build.bind(0), "Begin")
    _focus_later(go)
    _button("Main menu", Vector2(230, 570), Vector2(160, 52), func(): finished.emit({"action": "menu"}), "MainMenu")
    if _arena_data.has("alpha_characters"):
        _button("Custom armies" if _full_crew else "Full crews", Vector2(410, 570), Vector2(210, 52), _switch_mode, "Mode")
    if _arena_data.has("scenarios"):
        _button("Arena trials", Vector2(970, 570), Vector2(160, 52), show_arena, "Arena")

    if not catalog.get("playtests", []).is_empty():
        _button("Playtest series  →", Vector2(230, 652), Vector2(220, 52), open_series, "Playtests")
        _label("80 battles  ·  All five factions  ·  1,000–20,000 gold  ·  Reviews saved locally",
            Vector2(470, 652), Vector2(660, 52), 16, GOLD)

func _switch_mode() -> void:
    _full_crew = not _full_crew
    show_setup()

func _save_setup() -> void:
    _before_arena = {"factions": factions, "armies": armies, "layout": layout, "budget": budget, "seed": battle_seed, "swap": swap_sides}

func _start_full_crew() -> void:
    _save_setup()
    factions = _crew_factions.duplicate()
    layout = _crew_layout
    battle_seed = _crew_seed if _crew_seed > 0 else int(randi() % 2147483647)
    swap_sides = false
    budget = 0  # Fixed rosters use the bridge's unpriced battle mode.
    armies = []
    for id in factions:
        var troops: Array = _arena_data.armies[id].balanced
        var characters: Array = _arena_data.alpha_characters[id]
        if troops.size() != 5 or characters.size() != 2:
            _show_error("The full crew for %s needs five troop stacks and two characters." % id)
            return
        armies.append(slots_from(troops + characters))
    start_battle()

func show_arena() -> void:
    var data := _arena_data
    if not data.get("scenarios") is Array:
        _show_error("Could not read the arena trials.")
        return
    phase = "arena"
    _clear()
    _label("ARENA TRIALS", Vector2(110, 30), Vector2(1060, 50), 30, GOLD)
    _label("Fixed armies  ·  %d gold each  ·  seed %d  ·  %s. Choose a fight, then swap sides after the result." % [
        int(data.budget), int(data.seed), "hotseat" if opponent == "human" else "against the AI"], Vector2(110, 84), Vector2(1060, 40), 17, DIM)
    for i in data.scenarios.size():
        var trial: Dictionary = data.scenarios[i]
        var y: int = 116 + i * 65
        _panel(Rect2(100, y, 1080, 61))
        var fight := _button(str(trial.name), Vector2(115, y + 5), Vector2(210, 51), _start_trial.bind(data, trial), "Trial%d" % i)
        if i == 0: _focus_later(fight)
        var first := _faction(str(trial.first[0]))
        var second := _faction(str(trial.second[0]))
        _label("%s  ·  %s     vs     %s  ·  %s" % [first.name, trial.first[1], second.name, trial.second[1]],
            Vector2(350, y + 4), Vector2(810, 28), 18, GOLD)
        _label(str(trial.prompt), Vector2(350, y + 30), Vector2(810, 29), 16)
    _button("Back to setup", Vector2(110, 710), Vector2(210, 46), show_setup, "Back")

func _start_trial(data: Dictionary, trial: Dictionary) -> void:
    _save_setup()
    budget = int(data.budget)
    battle_seed = int(data.seed)
    layout = str(trial.layout)
    swap_sides = false
    factions = []
    armies = []
    for side in [trial.first, trial.second]:
        var pieces: Array = data.armies[side[0]][side[1]]
        var verdict := check_army(pieces)
        if not verdict.ok or int(verdict.cost) != budget:
            _show_error("The %s army no longer fits the arena budget." % str(trial.name))
            return
        factions.append(side[0])
        armies.append(slots_from(pieces))
    start_battle()

func _form_option(grid: GridContainer, node_name: String, caption: String) -> OptionButton:
    var label := Label.new()
    label.text = caption
    label.custom_minimum_size = Vector2(330, 40)
    label.add_theme_font_size_override("font_size", 18)
    label.add_theme_color_override("font_color", TEXT)
    grid.add_child(label)
    var option := OptionButton.new()
    option.name = node_name
    option.custom_minimum_size = Vector2(460, 40)
    grid.add_child(option)
    return option

func _setup_note() -> void:
    var note: Label = page.get_node_or_null("Next")
    if note == null: return
    if _full_crew:
        var lines: Array[String] = []
        for id in _crew_factions:
            var faction := _faction(id)
            var names: Array[String] = []
            for entry in _arena_data.alpha_characters[id]:
                names.append(str(_class(faction, entry["class"]).name))
            lines.append("%s   ·   %s" % [faction.name, "  +  ".join(names)])
        page.get_node("Jobs").text = "\n".join(lines)
        note.text = "Rematch to repeat the seed, or swap sides after the battle."
        return
    var first := _faction(factions[0])
    var other := _faction(factions[1])
    page.get_node("Jobs").text = "%s  ·  %s\nAgainst %s  ·  %s" % [first.land, first.job, other.name, other.counter]
    note.text = "Next: Player 1 buys an army, then hands the screen to Player 2, who buys theirs unseen." if opponent == "human" \
        else "Next: you buy your army. The AI then buys its own with the same gold, and the battle begins."

func set_faction(index: int, id: String) -> void:
    if _full_crew:
        _crew_factions[index] = id
        _setup_note()
        return
    if factions[index] == id: return
    factions[index] = id
    armies[index] = _empty_army()   # another roster: the old army cannot be kept
    _setup_note()

func set_opponent(kind: String) -> void:
    opponent = kind
    _setup_note()

# ── Army builder ──────────────────────────────────────────────────────────────

func show_build(index: int) -> void:
    phase = "build"
    building = index
    swap_sides = false
    _focus_slot = -1
    _clear()
    var faction := _faction(factions[index])
    var rule: Dictionary = catalog.get("rule", {})
    _label("%s  ·  BUY YOUR ARMY  ·  %s" % [owner_name(index).to_upper(), str(faction.get("name", "")).to_upper()], Vector2(40, 20), Vector2(1200, 40), 26, GOLD).name = "Heading"
    _label("%d gold to spend. Fill up to %d slots: troop stacks (pick a troop, then how many) and at most %d special characters (pick a class, then its level). At least %d troop stack." % [
        budget, _slots(), int(rule.get("max_specials", 2)), int(rule.get("min_stacks", 1))], Vector2(40, 62), Vector2(1200, 44), 15, DIM)
    _panel(Rect2(30, 112, 790, 548))
    _panel(Rect2(832, 112, 432, 630))   # down to the Ready button: the longest class reads without scrolling
    var scroll := ScrollContainer.new()
    scroll.position = Vector2(40, 120)
    scroll.size = Vector2(772, 532)
    scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
    page.add_child(scroll)
    rows_box = VBoxContainer.new()
    rows_box.name = "Slots"
    rows_box.size_flags_horizontal = Control.SIZE_EXPAND_FILL
    rows_box.add_theme_constant_override("separation", 8)
    scroll.add_child(rows_box)
    detail = RichTextLabel.new()
    detail.name = "Detail"
    detail.bbcode_enabled = true
    detail.position = Vector2(840, 118)   # to the window's margin and down to the Ready row: a class's tree is long
    detail.size = Vector2(418, 618)
    detail.add_theme_font_size_override("normal_font_size", 14)
    detail.add_theme_font_size_override("bold_font_size", 14)
    detail.add_theme_color_override("default_color", TEXT)
    page.add_child(detail)
    total_label = _label("", Vector2(40, 668), Vector2(780, 28), 19, GOLD)
    total_label.name = "Total"
    error_label = _label("", Vector2(40, 698), Vector2(780, 48), 15, BAD)
    error_label.name = "Problem"
    _button("Back to setup", Vector2(40, 748), Vector2(170, 42), show_setup, "Back")
    var fill := _button("Suggest an army", Vector2(226, 748), Vector2(190, 42), fill_suggested, "Suggest")
    fill.tooltip_text = "Fills the slots with a ready-made army for this gold. Press again for another one; change anything afterwards."
    _button("Clear", Vector2(432, 748), Vector2(110, 42), clear_army, "Clear")
    var last := index == 1 or opponent != "human"
    ready_button = _button("Ready  ·  to the battlefield  →" if last else "Ready  ·  hand the screen to Player 2  →", Vector2(832, 748), Vector2(418, 42), confirm_army, "Ready")
    _build_rows()

## "Suggest an army": the engine's ready-made army for this faction and gold, or its reason for none.
func fill_suggested() -> void:
    var reply := suggest(factions[building])
    if reply.get("ok", false):
        armies[building] = slots_from(reply.get("army", []))
        _suggest_error = ""
    else: _suggest_error = "No army could be suggested: %s" % str(reply.get("error", "the battle rules gave no reason."))
    _focus_slot = -1
    _queue_rebuild()

func clear_army() -> void:
    _suggest_error = ""
    armies[building] = _empty_army()
    _focus_slot = -1
    _queue_rebuild()

func _queue_rebuild() -> void:
    if _rebuild_queued: return
    _rebuild_queued = true
    _rebuild.call_deferred()

func _rebuild() -> void:
    _rebuild_queued = false
    if phase == "build" and rows_box != null: _build_rows()

## One row per slot: what stands in it (nothing, a troop, a class), how many or
## which level, and its price; for a class whose level has reached a choice, its
## two paths. The columns have fixed widths, so a price of any length stays in the panel.
func _build_rows() -> void:
    for child in rows_box.get_children():
        rows_box.remove_child(child)
        child.queue_free()
    var faction := _faction(factions[building])
    _row_costs.clear()
    for slot in _slots():
        var entry: Dictionary = armies[building][slot]
        var row := VBoxContainer.new()
        row.name = "Slot%d" % (slot + 1)
        row.add_theme_constant_override("separation", 3)
        rows_box.add_child(row)
        var line := HBoxContainer.new()
        line.name = "Line"
        line.add_theme_constant_override("separation", 6)
        row.add_child(line)
        var number := Label.new()
        number.text = "%d." % (slot + 1)
        number.custom_minimum_size = Vector2(22, 36)
        number.add_theme_color_override("font_color", DIM)
        line.add_child(number)
        var kind := OptionButton.new()
        kind.name = "Kind"
        kind.fit_to_longest_item = false   # the row decides its width, not its longest item
        kind.clip_text = true
        kind.custom_minimum_size = Vector2(280, 36)
        kind.size_flags_horizontal = Control.SIZE_EXPAND_FILL
        kind.add_theme_font_size_override("font_size", 14)
        kind.add_item("—  empty slot  —")
        kind.set_item_metadata(0, {})
        for unit in faction.get("units", []):
            kind.add_item("%s  ·  troop, tier %d  ·  %d gold each" % [str(unit.name), int(unit.tier), int(unit.cost_gold)])
            kind.set_item_metadata(kind.item_count - 1, {"id": str(unit.id)})
            if entry.get("id", "") == unit.id: kind.select(kind.item_count - 1)
        for definition in faction.get("classes", []):
            var hire: Array = definition.get("cost_gold_by_level", [])
            kind.add_item("%s  ·  special character, %s  ·  from %d gold" % [str(definition.name), str(definition.style), int(hire[0]) if not hire.is_empty() else 0])
            kind.set_item_metadata(kind.item_count - 1, {"class": str(definition.id)})
            if entry.get("class", "") == definition.id: kind.select(kind.item_count - 1)
        kind.item_selected.connect(func(item: int):
            var pick: Dictionary = kind.get_item_metadata(item)
            if pick.has("id"): set_slot_unit(slot, pick.id)
            elif pick.has("class"): set_slot_class(slot, pick["class"])
            else: set_slot_empty(slot))
        line.add_child(kind)
        var caption := _small("how many" if entry.has("id") else ("level" if entry.has("class") else ""))
        caption.custom_minimum_size = Vector2(62, 36)
        caption.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
        caption.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
        line.add_child(caption)
        if entry.has("id"):
            var count := SpinBox.new()
            count.name = "Count"
            count.min_value = 1
            count.max_value = 999
            count.value = int(entry.count)
            count.custom_minimum_size = Vector2(104, 36)
            count.value_changed.connect(func(value: float): set_count(slot, int(value)))
            line.add_child(count)
        elif entry.has("class"):
            var definition := _class(faction, entry["class"])
            var level := SpinBox.new()
            level.name = "Level"
            level.min_value = 1
            level.max_value = int(definition.get("max_level", 1))
            level.value = int(entry.level)
            level.custom_minimum_size = Vector2(104, 36)
            level.tooltip_text = "Levels 1 to %d. A higher level costs more and is stronger; some levels open a choice of path." % int(definition.get("max_level", 1))
            level.value_changed.connect(func(value: float): set_level(slot, int(value)))
            line.add_child(level)
        else:
            var gap := Control.new()   # keeps the price column in line on an empty row
            gap.custom_minimum_size = Vector2(104, 36)
            line.add_child(gap)
        var cost := Label.new()
        cost.name = "Cost"
        cost.custom_minimum_size = Vector2(112, 36)
        cost.clip_text = true
        cost.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
        cost.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
        cost.add_theme_color_override("font_color", GOLD)
        line.add_child(cost)
        _row_costs.append(cost)
        if entry.has("class"):
            for node in _open_choices(entry):
                row.add_child(_choice_row(slot, entry, node))
                # Show earlier decisions for editing, then only the next open pair.
                if not node.choice.any(func(option): return str(option.id) in entry.branches):
                    break
    _update_costs()

## The two paths of one choice in a class's tree, as two buttons side by side:
## the one taken is ticked and framed in gold, the other says it can be clicked.
func _choice_row(slot: int, entry: Dictionary, node: Dictionary) -> Control:
    var choice := HBoxContainer.new()
    choice.name = "Choice"
    choice.add_theme_constant_override("separation", 8)
    var taken := false
    for option in node.choice: taken = taken or str(option.id) in entry.branches
    var lead := _small("Level %d" % int(node.level) if taken else "Level %d: pick ONE\nof these options →" % int(node.level))
    lead.name = "Lead"
    lead.custom_minimum_size = Vector2(128, 62)
    lead.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
    lead.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
    lead.add_theme_color_override("font_color", DIM if taken else GOLD)
    choice.add_child(lead)
    for option in node.choice:
        var chosen: bool = str(option.id) in entry.branches
        var pick := Board.WrapTipButton.new()   # its tooltip is the path in full, wrapped
        pick.name = "Option_" + str(option.id)
        pick.toggle_mode = true
        pick.button_pressed = chosen
        var head := "✓ %s  ·  CHOSEN" % str(option.name) if chosen else "%s  ·  click to %s" % [str(option.name), "switch" if taken else "choose"]
        pick.text = "%s\n%s" % [head, str(option.description)]
        pick.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
        pick.custom_minimum_size = Vector2(240, 62)
        pick.size_flags_horizontal = Control.SIZE_EXPAND_FILL
        pick.mouse_default_cursor_shape = Control.CURSOR_POINTING_HAND
        pick.add_theme_font_size_override("font_size", 12)
        # Both look like buttons: the open one in the game's button brown, the taken one framed in gold.
        var open := StyleBoxFlat.new()
        open.bg_color = Color("392b1c")
        open.border_color = Color("a8843f")
        open.set_border_width_all(1)
        open.set_content_margin_all(5)
        var hover := open.duplicate() as StyleBoxFlat
        hover.bg_color = Color("51402b")
        hover.border_color = GOLD
        var held := open.duplicate() as StyleBoxFlat
        held.bg_color = Color("26372c")
        held.border_color = GOLD
        held.set_border_width_all(2)
        pick.add_theme_stylebox_override("normal", open)
        pick.add_theme_stylebox_override("hover", hover)
        for state_name in ["pressed", "hover_pressed"]: pick.add_theme_stylebox_override(state_name, held)
        pick.add_theme_color_override("font_color", TEXT)
        pick.add_theme_color_override("font_pressed_color", GOLD)
        pick.add_theme_color_override("font_hover_pressed_color", GOLD)
        pick.tooltip_text = _option_help(option)
        pick.pressed.connect(choose_branch.bind(slot, str(option.id)))
        choice.add_child(pick)
    return choice

func _small(text: String) -> Label:
    var label := Label.new()
    label.text = text
    label.add_theme_font_size_override("font_size", 13)
    label.add_theme_color_override("font_color", DIM)
    return label

## Asks the engine about the army on screen and shows its answer: the cost, the
## gold left, why it may not be fielded (its `error`, in the player's names;
## never `detail`); Ready stays shut until it may.
func _update_costs() -> void:
    last_check = check_army(armies[building])
    for slot in _row_costs.size():
        var entry: Dictionary = armies[building][slot]
        # One slot's price: the engine's cost for that piece alone.
        _row_costs[slot].text = "" if entry.is_empty() else "%d gold" % int(check_army([entry]).get("cost", 0))
    var left := int(last_check.get("left", 0))
    # Over the gold, the engine's sentence below says by how much: the total does not repeat it.
    total_label.text = "Army: %d gold of %d" % [int(last_check.get("cost", 0)), budget] + ("   ·   %d gold left" % left if left >= 0 else "")
    total_label.add_theme_color_override("font_color", GOLD if left >= 0 else BAD)
    error_label.text = str(last_check.get("error", ""))
    if not _suggest_error.is_empty():
        error_label.text = _suggest_error
        error_label.add_theme_color_override("font_color", BAD)
    elif last_check.get("ok", false):
        error_label.text = "This army may take the field."
        error_label.add_theme_color_override("font_color", GOOD)
    else: error_label.add_theme_color_override("font_color", BAD)
    ready_button.disabled = not last_check.get("ok", false)
    ready_button.tooltip_text = "" if last_check.get("ok", false) else "Not yet: %s" % str(last_check.get("error", ""))
    _update_detail()

func _stat_line(stats: Dictionary) -> String:
    var text := "Health %d · Attack %d · Defence %d · Damage %d–%d · Speed %d · Moves %d hexes" % [int(stats.get("hitPoints", 0)), int(stats.get("attack", 0)),
        int(stats.get("defense", 0)), int(stats.get("minDamage", 0)), int(stats.get("maxDamage", 0)), int(stats.get("speed", 0)), int(stats.get("moveRange", 0))]
    if int(stats.get("shots", 0)) > 0: text += " · Shoots (%d shots)" % int(stats.shots)
    return text

## "defender: makes the friends around it harder to hurt" (the style word alone when it has no line).
func _style_text(style: String) -> String:
    return "%s: %s" % [style, Board.STYLE_HELP[style]] if Board.STYLE_HELP.has(style) else style

## "+1 attack, +8 health" for a tree node's or an option's stat gains.
func _gain_text(stats: Dictionary) -> String:
    var parts: Array[String] = []
    for item in [["hitPoints", "health"], ["attack", "attack"], ["defense", "defence"], ["damage", "damage"], ["speed", "speed"]]:
        var amount := int(stats.get(item[0], 0))
        if amount != 0: parts.append("%s%d %s" % ["+" if amount > 0 else "−", absi(amount), item[1]])
    return ", ".join(parts)

## Lower case, words and numbers only ("it has +3 defence for 2 turns"): how two texts are compared.
static func plain(text: String) -> String:
    var out := ""
    for letter in text.to_lower():
        out += letter if (letter >= "a" and letter <= "z") or (letter >= "0" and letter <= "9") or letter in "+-%" else " "
    return " ".join(out.split(" ", false))

## A description cut where a reader pauses: after ".", ":" and ";".
static func clauses(text: String) -> Array[String]:
    var cut := RegEx.create_from_string("(?<=[.:;])\\s+")
    var out: Array[String] = []
    for piece in cut.sub(text, "\n", true).split("\n", false):
        if not piece.strip_edges().is_empty(): out.append(piece.strip_edges())
    return out

## What a granted ability's description adds to `said` (the description of the
## path that grants it, which restates it): the clauses `said` does not already
## hold, and the notes in brackets of those it does ("+4 from level 4"). A clause
## counts as said when its plain text stands in `said`, or when it only differs
## from one of `said`'s clauses by a closing word or two without a number in them
## ("…has -2 defence, always"). A note that says how the ability grows reads
## "Becomes +4 from level 4". The description whole when nothing was said; ""
## when all of it was.
static func ability_extra(description: String, said: String) -> String:
    var heard := " %s " % plain(said)
    var heard_clauses: Array = clauses(said).map(func(clause: String): return plain(clause).split(" ", false))
    var brackets := RegEx.create_from_string("\\s*\\(([^)]*)\\)")
    var digit := RegEx.create_from_string("[0-9]")
    var kept: Array = []       # [text, follows the piece before it in the description]
    var repeated := false
    var joined := false
    for clause in clauses(description):
        var words := plain(brackets.sub(clause, "", true)).split(" ", false)
        var known := (" %s " % " ".join(words)) in heard
        for other in heard_clauses:
            if known: break
            var same := 0
            while same < words.size() and same < other.size() and words[same] == other[same]: same += 1
            known = same >= 6 and same * 4 >= words.size() * 3 and digit.search(" ".join(words.slice(same))) == null
        if not known:
            kept.append([clause, joined])
            joined = true
            continue
        repeated = true
        joined = false
        for note in brackets.search_all(clause):
            var later := note.get_string(1).strip_edges()
            kept.append([("becomes " + later) if "from level" in later else later, false])
    if not repeated: return description
    # Pieces that followed one another keep their own punctuation; the others become sentences.
    var out := ""
    for piece in kept:
        var line: String = str(piece[0]).strip_edges()
        if line.is_empty(): continue
        if not piece[1]:
            if not out.is_empty(): out = out.rstrip(".:;") + ". "
            line = line[0].to_upper() + line.substr(1)
        else: out += " "
        out += line
    return "" if out.is_empty() else out.rstrip(".:;") + "."

## One line per ability: its name, how it is used, and its description. With
## `said` (the description of the path that grants it) only what that did not
## already say; the name always stands. `rich` = BBCode for the details panel,
## plain for a tooltip.
func _ability_text(abilities: Array, said := "", rich := true) -> String:
    var parts: Array[String] = []
    for ability in abilities:
        var kind := str(ability.get("kind", ""))
        var how := "used on its turn" if kind == "active" else "always on"
        if kind == "aura":
            # The engine's numbers at level 1, in the colour the aura's reach is outlined in on the field.
            var aura: Dictionary = ability.get("aura", {})
            how = "aura, always on"
            if not aura.is_empty() and rich: how += " · [color=#%s]%s[/color]" % [Board.AURA_COLORS.get(Board.aura_kind(aura), GOLD).to_html(false), Board.aura_gives(aura)]
        var text := str(ability.get("description", ""))
        if not said.is_empty(): text = ability_extra(text, said)
        var title := str(ability.get("name", ""))
        parts.append("%s (%s)%s" % ["[b]%s[/b]" % title if rich else title, how, "" if text.is_empty() else ": " + text])
    return "\n".join(parts)

## A path in full: its description once, then what the abilities it grants add to it, then its stat gains.
func _option_help(option: Dictionary) -> String:
    var said := str(option.get("description", ""))
    var parts: Array[String] = [said]
    var granted := _ability_text(option.get("abilities", []), said, false)
    if not granted.is_empty(): parts.append(granted)
    var gain := _gain_text(option.get("stats", {}))
    if not gain.is_empty(): parts.append(gain)
    return "\n".join(parts)

## The right-hand panel: the troop or class in the slot last touched, or the roster.
func _update_detail() -> void:
    if detail == null: return
    var faction := _faction(factions[building])
    var entry: Dictionary = armies[building][_focus_slot] if _focus_slot >= 0 else {}
    var lines: Array[String] = []
    var gold := GOLD.to_html(false)
    var dim := DIM.to_html(false)
    if entry.has("id"):
        var unit := _unit(faction, entry.id)
        lines.append("[font_size=19][color=#%s][b]%s[/b][/color][/font_size]" % [gold, str(unit.get("name", entry.id))])
        lines.append("[color=#%s]Troop · tier %d · %d gold each[/color]" % [dim, int(unit.get("tier", 0)), int(unit.get("cost_gold", 0))])
        lines.append(_stat_line(unit))
        lines.append("[color=#%s]%s[/color]" % [dim, SPEED_HELP])
        if not str(unit.get("description", "")).is_empty(): lines.append(str(unit.description))
        var traits: Array = unit.get("abilities", [])
        if not traits.is_empty(): lines.append("[color=#%s]Traits: %s[/color]" % [dim, ", ".join(PackedStringArray(traits.map(func(tag): return str(tag).replace("_", " "))))])
    elif entry.has("class"):
        var definition := _class(faction, entry["class"])
        var prices: Array = definition.get("cost_gold_by_level", [])
        lines.append("[font_size=19][color=#%s][b]%s[/b][/color][/font_size]  %s" % [gold, str(definition.get("name", "")), str(definition.get("title", ""))])
        lines.append("[color=#%s]Special character · %s · one figure: when it falls it is out of the fight[/color]" % [dim, _style_text(str(definition.get("style", "")))])
        lines.append(str(definition.get("description", "")))
        var price_text: Array[String] = []
        for level in prices.size(): price_text.append("%d: %d" % [level + 1, int(prices[level])])
        lines.append("[color=#%s]Gold by level — %s[/color]" % [dim, "  ·  ".join(price_text)])
        lines.append("At level 1: " + _stat_line(definition.get("stats", {})))
        lines.append("[color=#%s]%s[/color]" % [dim, SPEED_HELP])
        var growth := _gain_text(definition.get("growth", {}))
        if not growth.is_empty(): lines.append("Each level above 1: %s" % growth)
        for node in definition.get("tree", []):
            if int(node.level) > maxi(2, int(entry.level)): continue
            if not str(node.get("requires", "")).is_empty() and node.requires not in entry.get("branches", []): continue
            var head := "[color=#%s]Level %d%s[/color]" % [gold, int(node.level), (" (path: %s)" % _option_name(definition, str(node.requires))) if not str(node.get("requires", "")).is_empty() else ""]
            var body: Array[String] = []
            if not str(node.get("mastery", "")).is_empty(): body.append("Mastery · " + str(node.mastery))
            if not node.get("abilities", []).is_empty(): body.append(_ability_text(node.abilities))
            var gain := _gain_text(node.get("stats", {}))
            if not gain.is_empty(): body.append(gain)
            if not node.get("choice", []).is_empty():
                body.append("choose one of the two options under the slot")
                for option in node.choice:
                    # The path's own description once; after it only what its abilities add, each by name.
                    var path: Array[String] = ["  • [b]%s[/b] — %s" % [str(option.name), str(option.get("description", ""))]]
                    var granted := _ability_text(option.get("abilities", []), str(option.get("description", "")))
                    for line in granted.split("\n", false): path.append(line)
                    var path_gain := _gain_text(option.get("stats", {}))
                    if not path_gain.is_empty(): path.append(path_gain)
                    body.append(" → ".join(path))
            lines.append(head + " — " + "\n".join(body))
    else:
        lines.append("[font_size=19][color=#%s][b]%s[/b][/color][/font_size]" % [gold, str(faction.get("name", ""))])
        lines.append(str(faction.job))
        lines.append("[color=#%s]Pick what stands in a slot on the left; its details show here.[/color]" % dim)
        lines.append("[b]Troops[/b]")
        for unit in faction.get("units", []):
            lines.append("%s — tier %d, %d gold each" % [str(unit.name), int(unit.tier), int(unit.cost_gold)])
        if not faction.get("classes", []).is_empty(): lines.append("[b]Special characters[/b] [color=#%s](one figure each; its style says how it plays)[/color]" % dim)
        for definition in faction.get("classes", []):
            var hire: Array = definition.get("cost_gold_by_level", [])
            lines.append("%s — [color=#%s]%s[/color]. From %d gold." % [str(definition.name), gold, _style_text(str(definition.get("style", ""))), int(hire[0]) if not hire.is_empty() else 0])
        lines.append("[color=#%s]%s[/color]" % [dim, SPEED_HELP])
    detail.text = "\n".join(lines)
    # The largest size at which the whole text fits the panel; it scrolls only when even 11 is too much.
    for font_size in [14, 13, 12, 11]:
        for font in ["normal_font_size", "bold_font_size"]: detail.add_theme_font_size_override(font, font_size)
        if detail.get_content_height() <= detail.size.y: break

func _option_name(definition: Dictionary, option_id: String) -> String:
    for node in definition.get("tree", []):
        for option in node.get("choice", []):
            if str(option.id) == option_id: return str(option.name)
    return option_id

## Ready: the army is fixed (only if the engine passes it). Against the AI the
## other army is bought now; with two players the screen is handed over first.
func confirm_army() -> bool:
    last_check = check_army(armies[building])
    if not last_check.get("ok", false):
        if error_label != null: error_label.text = str(last_check.get("error", ""))
        return false
    if building == 0 and opponent == "human":
        if _ai_bought: armies[1] = _empty_army()   # Player 2 buys their own, from nothing
        _ai_bought = false
        show_handover()
        return true
    if building == 0:
        # The AI's army is the engine's own purchase, with a fresh seed every battle.
        var reply := suggest(factions[1])
        if not reply.get("ok", false):
            if error_label != null:
                error_label.text = "The AI could not buy an army for %d gold: %s" % [budget, str(reply.get("error", "the battle rules gave no reason."))]
                error_label.add_theme_color_override("font_color", BAD)
            return false
        armies[1] = slots_from(reply.get("army", []))
        _ai_bought = true
    return start_battle()

# ── Hand-over (two players) ───────────────────────────────────────────────────

func show_handover() -> void:
    phase = "handover"
    _clear()
    _label("PASS THE SCREEN TO PLAYER 2", Vector2(40, 230), Vector2(1200, 50), 32, GOLD).horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
    _label("Player 1's army is bought and hidden.\nPlayer 2: when Player 1 is not looking, press the button and buy your own army with the same %d gold." % budget,
        Vector2(190, 310), Vector2(900, 90), 18, TEXT).horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
    var go := _button("I am Player 2  ·  buy my army", Vector2(465, 440), Vector2(350, 52), show_build.bind(1), "Continue")
    _focus_later(go)

# ── Battle ────────────────────────────────────────────────────────────────────

func start_battle() -> bool:
    if is_instance_valid(battle): battle.queue_free()
    var view: Control = CombatView.new()
    view.data_dir = data_dir
    view.animation_speed = animation_speed
    view.side_names = {"player": commander_name("player"), "enemy": commander_name("enemy")}
    view.return_text = "See both sides' losses"
    if _playing_series:
        view.return_text = "Review battle"
        view.playtest_events.connect(_book.observe)
        view.playtest_ended.connect(_book.finish)
    add_child(view)
    var options := {"layout": layout, "control": {"player": "human", "enemy": "human" if opponent == "human" else "ai"}, "swap_sides": swap_sides, "budget": budget}
    if battle_seed >= 0: options["seed"] = battle_seed
    var title := "%s  vs  %s" % [str(_faction(factions[army_on("player")]).get("name", "")), str(_faction(factions[army_on("enemy")]).get("name", ""))]
    if not view.begin_skirmish(army_json(armies[0]), army_json(armies[1]), options, title):
        var problem: String = view.last_error
        view.queue_free()
        if phase == "build" and error_label != null: error_label.text = problem
        else: _show_error("The battle could not start: %s" % problem)
        return false
    battle = view
    phase = "battle"
    _clear()
    page.hide()
    view.finished.connect(_battle_finished)
    return true

func _battle_finished(state: Dictionary) -> void:
    result = state
    if is_instance_valid(battle): battle.queue_free()
    battle = null
    page.show()
    if _playing_series:
        _book.finish(state)
        _restore_setup()
        _show_review(_book.current)
    else:
        show_result()

# ── Result ────────────────────────────────────────────────────────────────────

## What one side brought and lost in all, as the result screen says it (state.battle.sides).
func side_report(side: String) -> Array[String]:
    var record: Dictionary = result.get("battle", {}).get("sides", {}).get(side, {})
    return [
        "Troops lost: %d of %d" % [int(record.get("troops_lost", 0)), int(record.get("troops", 0))],
        "Troop stacks wiped out: %d of %d" % [int(record.get("stacks_lost", 0)), int(record.get("stacks", 0))],
        "Special characters fallen: %d of %d" % [int(record.get("characters_fallen", 0)), int(record.get("characters", 0))]]

## One line per stack a side fielded (state.battle.per_stack): "Woad Runners — lost 12 of 20",
## and for a special character "Tarian — fell" or "Tarian — still standing".
func stack_report(side: String) -> Array[String]:
    var characters := {}
    for unit in result.get("units", []):
        if unit.get("companion", false): characters[str(unit.key)] = true
    var lines: Array[String] = []
    for entry in result.get("battle", {}).get("per_stack", []):
        if str(entry.get("side", "")) != side: continue
        var lost := int(entry.get("lost", 0))
        var start := int(entry.get("start", 0))
        if characters.has(str(entry.get("key", ""))): lines.append("%s — %s" % [str(entry.name), "fell" if lost >= start and start > 0 else "still standing"])
        else: lines.append("%s — lost %d of %d%s" % [str(entry.name), lost, start, "  (wiped out)" if lost >= start and start > 0 else ""])
    return lines

func show_result() -> void:
    phase = "result"
    _clear()
    var record: Dictionary = result.get("battle", {})
    var winner := str(record.get("winner", ""))
    var conceded := str(result.get("conceded", ""))
    var heading := _label(("%s WINS THE BATTLE" % commander_name(winner).to_upper()) if not winner.is_empty() else "THE BATTLE IS OVER", Vector2(40, 22), Vector2(1200, 50), 32, GOLD)
    heading.name = "Winner"
    heading.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
    var how := "%s conceded the field." % commander_name(conceded) if not conceded.is_empty() else "The other army was destroyed to the last stack."
    var sub := _label(how, Vector2(40, 74), Vector2(1200, 26), 16, DIM)
    sub.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
    var column := 0
    for side in ["player", "enemy"]:
        var left := 110.0 + column * 550.0
        _panel(Rect2(left, 112, 510, 420))
        # Each side keeps the colour it had in the battle; the winner is marked by a badge, not a colour.
        var title := _label("%s  ·  %s army" % [commander_name(side).to_upper(), str(_faction(factions[army_on(side)]).get("name", ""))],
            Vector2(left + 20, 124), Vector2(370, 30), 20, SIDE_COLOURS[side])
        title.name = "Title_" + side
        if side == winner:
            _panel(Rect2(left + 392, 122, 104, 32))
            var badge := _label("WINNER", Vector2(left + 392, 124), Vector2(104, 28), 18, GOLD)
            badge.name = "Badge_" + side
            badge.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
        var body := _label("\n".join(side_report(side)), Vector2(left + 20, 162), Vector2(470, 78), 17, TEXT)
        body.name = "Losses_" + side
        _label("Stack by stack", Vector2(left + 20, 246), Vector2(470, 22), 14, DIM)
        var stacks := stack_report(side)
        var each := _label("\n".join(stacks), Vector2(left + 20, 268), Vector2(470, 256), 16 if stacks.size() <= 9 else 13, TEXT)
        each.name = "Stacks_" + side
        each.clip_text = true
        column += 1
    var again := _button("Rematch", Vector2(110, 548), Vector2(250, 48), rematch, "Rematch")
    _focus_later(again)
    var swap_text := "Swap sides" if opponent == "human" else "Swap armies"
    _button(swap_text, Vector2(380, 548), Vector2(250, 48), swap_and_rematch, "Swap")
    _button("New setup", Vector2(650, 548), Vector2(250, 48), show_setup, "NewSetup")
    _button("Main menu", Vector2(920, 548), Vector2(250, 48), func(): finished.emit({"action": "menu"}), "MainMenu")
    var swap_help := "Swap sides: the same two armies, each player keeping their own, but starting from the other side of the field." if opponent == "human" \
        else "Swap armies: the same two armies, but you command the one the AI had, and the AI commands yours."
    _label("Rematch: the same two armies fight again from the same sides.\n%s\nNew setup returns to the matchup screen." % swap_help, Vector2(110, 608), Vector2(1060, 90), 15, DIM)

func rematch() -> bool:
    return start_battle()

func swap_and_rematch() -> bool:
    swap_sides = not swap_sides
    if start_battle(): return true
    swap_sides = not swap_sides
    return false

# ── Human playtests ──────────────────────────────────────────────────────────

func open_series() -> void:
    _book = Notebook.new(catalog.playtests, opponent, playtest_root)
    _show_schedule()

func _series_name(game: Dictionary, side: int) -> String:
    var id := str(game.factions[side])
    return str(_faction(id).get("name", id))

func _field_title(game: Dictionary) -> String:
    for field in _layouts():
        if field.id == game.layout: return str(field.name)
    return str(game.layout).capitalize()

func _mirror(index: int) -> int:
    return (index + (_book.games.size() >> 1)) % _book.games.size()

func _show_schedule(selected := -1) -> void:
    phase = "schedule"
    _clear()
    var done := _book.progress()
    var first := _book.next_index()
    if selected < 0: selected = maxi(0, first)
    _label("PLAYTEST SERIES", Vector2(56, 24), Vector2(500, 48), 32, GOLD)
    var standing := "%d / %d reviewed" % [done.size(), _book.games.size()]
    if first < 0: standing += "   ·   Series complete"
    _label(standing, Vector2(590, 30), Vector2(620, 36), 21, GOOD).horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
    _label("Troops only    /    %s    /    Battles 41–80 reverse the armies from 1–40. Play in any order." % [
        "Hotseat" if opponent == "human" else "Against the AI"], Vector2(56, 76), Vector2(1168, 32), 17, DIM)
    var list := ItemList.new()
    list.name = "Schedule"
    list.position = Vector2(56, 128)
    list.size = Vector2(474, 476)
    list.add_theme_font_size_override("font_size", 16)
    list.add_theme_constant_override("v_separation", 10)
    page.add_child(list)
    for i in _book.games.size():
        var game: Dictionary = _book.games[i]
        var status := "  ·  done" if done.has(i) else ""
        if not _book.latest(i).get("reviewed", true): status = "  ·  draft"
        list.add_item("%02d    %s  vs  %s    ·    %d g%s" % [
            i + 1, _series_name(game, 0), _series_name(game, 1), int(game.budget), status])
        list.set_item_tooltip(i, "%s  ·  Seed %d" % [_field_title(game), int(game.seed)])
        if done.has(i): list.set_item_custom_fg_color(i, GOOD)
    list.select(selected)
    list.call_deferred("ensure_current_is_visible")
    list.item_selected.connect(_preview_game)
    list.item_activated.connect(_play_game)
    _panel(Rect2(550, 128, 674, 476))
    var preview := Control.new()
    preview.name = "Preview"
    preview.position = Vector2(570, 146)
    preview.size = Vector2(634, 440)
    page.add_child(preview)
    _preview_game(selected)
    _button("Back to setup", Vector2(56, 628), Vector2(186, 48), show_setup, "Back")
    var export_button := _button("Export reviews", Vector2(258, 628), Vector2(190, 48), _export_reviews, "ExportReviews")
    export_button.disabled = _book.history.is_empty()
    var archive := OptionButton.new()
    archive.name = "Archive"
    archive.position = Vector2(550, 628)
    archive.size = Vector2(674, 48)
    archive.fit_to_longest_item = false
    archive.add_item("Review history  ·  %d battles" % _book.history.size())
    for i in range(_book.history.size() - 1, -1, -1):
        var old := _book.history[i]
        archive.add_item("#%02d    %s vs %s    ·    %s%s" % [int(old.number),
            _series_name(old.matchup, 0), _series_name(old.matchup, 1),
            str(old.utc).replace("T", " "), "" if old.reviewed else "   ·   draft"])
    archive.disabled = _book.history.is_empty()
    archive.item_selected.connect(func(item: int):
        if item > 0: _show_review(_book.history[_book.history.size() - item]))
    page.add_child(archive)
    _message = _label(_book.problem if not _book.problem.is_empty() else
        "Each attempt has its own local review. Export combines this series into a single JSON file.",
        Vector2(56, 692), Vector2(1168, 82), 16, DIM if _book.problem.is_empty() else BAD)

func _preview_game(index: int) -> void:
    var panel: Control = page.get_node("Preview")
    for child in panel.get_children():
        panel.remove_child(child)
        child.queue_free()
    var game: Dictionary = _book.games[index]
    var last := _book.latest(index)
    var heading := _label("BATTLE %02d    /    %s    /    %d gold each" % [
        index + 1, _field_title(game), int(game.budget)], Vector2(0, 0), Vector2(630, 36), 21, GOLD)
    heading.reparent(panel, false)
    var details := _label("Seed %d    ·    %s    ·    Reverse fixture #%02d" % [int(game.seed),
        "Batch purchases" if game.draft == "batch" else "Individual purchases", _mirror(index) + 1],
        Vector2(0, 37), Vector2(630, 28), 16, DIM)
    details.reparent(panel, false)
    for i in 2:
        var faction := _faction(str(game.factions[i]))
        var side := "player" if i == 0 else "enemy"
        var title := _label("%s   /   %s" % [commander_name(side), _series_name(game, i)],
            Vector2(i * 320, 86), Vector2(310, 32), 18, SIDE_COLOURS[side])
        title.reparent(panel, false)
        var lines: Array[String] = []
        for piece in game.armies[i]:
            lines.append("%d × %s" % [int(piece.count), str(_unit(faction, str(piece.id)).get("name", piece.id))])
        var roster := _label("\n".join(lines), Vector2(i * 320, 126), Vector2(310, 208), 17)
        roster.reparent(panel, false)
    var tip := "Watch for the first move that leaves the other side without a good reply."
    if game.layout == "broken_ground": tip = "Watch for turns lost detouring around trees and chances to block a push."
    if game.layout == "narrow_ford": tip = "Can either side break the screen at a crossing without sacrificing a stack?"
    if game.layout == "open_flanks": tip = "What happens when the faster stacks get ahead of their support?"
    var present := {}
    for army in game.armies:
        for unit in army: present[unit.id] = true
    if present.has("frost_giant") and game.layout == "broken_ground":
        tip = "Try Crushing Blow near the trees. Would a clear push have bought more time than the extra damage?"
    if present.has("pharaoh_lich") and present.has("frost_giant"):
        tip = "Can the giants reach the Lich together? Watch who takes the first concentrated fire."
    if present.has("reed_pilot") and game.layout == "narrow_ford":
        tip = "Can a Channel Pilot hold one crossing long enough for allies to win the other?"
    if present.has("cruth_venom_slinger") and present.has("gododdin_rider"):
        tip = "Can the Riders reach a poisoned enemy in time? Check who acts before the second poison tick."
    if not last.is_empty() and not last.reviewed: tip = "This battle has a review draft. Open it to finish your notes."
    var prompt := _label(tip, Vector2(0, 322), Vector2(634, 52), 16, DIM)
    prompt.reparent(panel, false)
    var play := _button("Deploy  →" if last.is_empty() else "Play again", Vector2(0, 390), Vector2(196, 46),
        _play_game.bind(index), "Deploy")
    play.reparent(panel, false)
    var reverse := _button("Trade armies", Vector2(212, 390), Vector2(190, 46), _show_schedule.bind(_mirror(index)), "Trade")
    reverse.reparent(panel, false)
    if not last.is_empty():
        var read := _button("Open review", Vector2(418, 390), Vector2(212, 46), _show_review.bind(last), "Read")
        read.reparent(panel, false)

func _play_game(index: int) -> void:
    var game: Dictionary = _book.games[index]
    _save_setup()
    _playing_series = true
    _book.begin(index)
    factions = game.factions.duplicate()
    armies = [slots_from(game.armies[0]), slots_from(game.armies[1])]
    layout = str(game.layout)
    budget = int(game.budget)
    battle_seed = int(game.seed)
    swap_sides = false
    if not start_battle(): _restore_setup()

func _export_reviews() -> void:
    var path := _book.export_reviews()
    if path.is_empty():
        _message.text = _book.problem
        _message.add_theme_color_override("font_color", BAD)
        return
    _message.text = "Saved %d battle reviews to %s" % [_book.history.size(), path]
    _message.add_theme_color_override("font_color", GOOD)
    OS.shell_show_in_file_manager(path)

func _review_side(entry: Dictionary, side: String, column: int) -> void:
    var left := 56 + 598 * column
    var battle_stats: Dictionary = entry.battle
    var stats: Dictionary = battle_stats.sides[side]
    var actions: Dictionary = entry.tactics[side]
    _panel(Rect2(left, 120, 570, 298))
    var lost := "%d / %d lost" % [int(stats.troops_lost), int(stats.troops)]
    _label("%s   ·   %s" % [_series_name(entry.matchup, column), commander_name(side)],
        Vector2(left + 16, 130), Vector2(382, 28), 19, SIDE_COLOURS[side])
    _label(lost, Vector2(left + 394, 130), Vector2(158, 28), 16).horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
    _label("%d damage    ·    %d pins    ·    %d combo hits    ·    %d impacts" % [
        int(battle_stats.total_damage[side]), int(actions.pins), int(actions.combo_hits), int(actions.impacts)],
        Vector2(left + 16, 162), Vector2(540, 26), 16, GOLD)
    var powers: Array[String] = []
    for power in actions.abilities:
        powers.append("%s ×%d" % [power, int(actions.abilities[power])])
    var used := _label("No active powers used" if powers.is_empty() else "   /   ".join(powers),
        Vector2(left + 16, 190), Vector2(540, 42), 14, DIM)
    used.tooltip_text = used.text
    used.clip_text = true
    var rows: Array[String] = []
    for row in battle_stats.per_stack:
        if row.side == side:
            rows.append("%s    ·    %d/%d lost    ·    %d damage    ·    %d kills" % [
                row.name, int(row.lost), int(row.start), int(row.damage), int(row.kills)])
    _label("\n".join(rows), Vector2(left + 16, 236), Vector2(540, 174), 15)

func _question(key: String, caption: String, options: Array, column: int) -> void:
    var left := 56 + 236 * column
    _label(caption, Vector2(left, 436), Vector2(224, 28), 16, GOLD)
    var pick := OptionButton.new()
    pick.name = key
    pick.position = Vector2(left, 470)
    pick.size = Vector2(222, 42)
    pick.fit_to_longest_item = false
    pick.add_item("Unsure")
    for option in options:
        pick.add_item(str(option))
        if _book.current.feedback.get(key, "") == option: pick.select(pick.item_count - 1)
    page.add_child(pick)
    _questions[key] = pick

func _show_review(entry: Dictionary) -> void:
    phase = "review"
    _clear()
    _questions.clear()
    _book.current = entry
    var game: Dictionary = entry.matchup
    var report: Dictionary = entry.battle
    var won := _series_name(game, 0 if report.winner == "player" else 1)
    _label("REVIEW   /   %02d      %s won%s" % [int(entry.number), won,
        " by concession" if not str(entry.conceded).is_empty() else ""],
        Vector2(56, 16), Vector2(760, 50), 28, GOLD)
    var rounds := "%d rounds   ·   %d without damage" % [
        int(entry.rounds), int(entry.rounds) - entry.rounds_with_damage.size()]
    if entry.auto_used: rounds += "   ·   Auto used"
    _label(rounds, Vector2(782, 22), Vector2(442, 40), 17, TEXT).horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
    var best: Dictionary = report.max_hit
    var line := "%s   /   %d gold   /   Seed %d" % [_field_title(game), int(game.budget), int(game.seed)]
    if int(best.amount) > 0: line += "      Biggest hit   ·   %s for %d" % [best.name, int(best.amount)]
    _label(line, Vector2(56, 70), Vector2(1168, 36), 17, DIM)
    _review_side(entry, "player", 0)
    _review_side(entry, "enemy", 1)
    _question("fun", "Fun", ["1 · Dull", "2", "3", "4", "5 · Excellent"], 0)
    _question("balance", "Who had the edge?", ["Even", _series_name(game, 0), _series_name(game, 1)], 1)
    _question("combos", "Combos", ["None", "Possible", "Useful", "Decisive"], 2)
    _question("pace", "Pace", ["Too quick", "Felt right", "Dragged"], 3)
    _question("cause", "What decided it?", ["Tactics", "AI mistake", "Army mix", "Unit strength", "Map", "Dice"], 4)
    _notes = TextEdit.new()
    _notes.name = "Notes"
    _notes.position = Vector2(56, 534)
    _notes.size = Vector2(1168, 110)
    _notes.wrap_mode = TextEdit.LINE_WRAPPING_BOUNDARY
    _notes.placeholder_text = "Which move or unit turned the fight? What could the other side have done? Include the round if you remember."
    _notes.text = str(entry.feedback.get("notes", ""))
    page.add_child(_notes)
    _message = _label(_book.problem if not _book.problem.is_empty() else
        "Battle recorded locally. Any button below saves your ratings and notes. You can edit them later.",
        Vector2(56, 652), Vector2(1168, 42), 16, DIM if _book.problem.is_empty() else BAD)
    _button("Save & series", Vector2(56, 712), Vector2(250, 52), _save_review.bind("list"), "Series")
    _button("Save & replay", Vector2(326, 712), Vector2(250, 52), _save_review.bind("again"), "Replay")
    _button("Save & trade armies", Vector2(596, 712), Vector2(282, 52), _save_review.bind("reverse"), "Reverse")
    _button("Save & next  →", Vector2(898, 712), Vector2(326, 52), _save_review.bind("next"), "Continue")

func _save_review(action: String) -> void:
    var answers := {"notes": _notes.text}
    for key in _questions:
        var pick: OptionButton = _questions[key]
        answers[key] = pick.get_item_text(pick.selected)
    if not _book.save_feedback(answers):
        _message.text = _book.problem
        _message.add_theme_color_override("font_color", BAD)
        return
    var index := int(_book.current.number) - 1
    match action:
        "again": _play_game(index)
        "reverse": _play_game(_mirror(index))
        "list": _show_schedule(index)
        _: _show_schedule()
