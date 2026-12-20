extends Node
## Root of the running game: plays the intro, then owns the screen stack and
## the adventure screen. Screens (combat, town, ...) are pushed onto `screens`
## over the adventure map. Start with --skip-intro (or SKIP_INTRO=1) to go
## straight to the menu.
##
## The game is a campaign (campaign.json, through the native bridge): a new
## expedition starts its first map; each map's ending leads, through a title
## card, to the next map with the company carried over. Continue reloads the
## campaign position and the save taken on the current map.

const Adventure = preload("res://scenes/desert.tscn")
const Intro = preload("res://scripts/intro.gd")
const Menu = preload("res://scripts/menu.gd")
const TitleCard = preload("res://scripts/title_card.gd")
const Skirmish = preload("res://scripts/skirmish_screen.gd")
const MapSkirmishSetup = preload("res://scripts/map_skirmish_setup.gd")

@onready var screens: ScreenStack = $Screens
var adventure: Node2D
var _menu_layer: CanvasLayer

## The campaign the game plays; tests point this at a fixture.
var campaign_path := "res://content/data/campaign.json"
## Where the campaign save and its map save live (side by side).
var save_dir := "user://"
## Skips the opening intro (tests; same as --skip-intro).
var skip_intro := false
## The native session that holds the campaign; it outlives each map's scene.
var bridge: RefCounted
## The last campaign problem, shown on the main menu.
var campaign_error := ""
## campaign.json as written, for presentation-only extras (a map's "prophecy").
var _campaign_source: Dictionary = {}
var _card_layer: CanvasLayer
var _skirmish_layer: CanvasLayer

func campaign_save_path() -> String: return save_dir.path_join("campaign.save.json")
## The map skirmish's own save (one slot, apart from the campaign's).
func skirmish_save_path() -> String: return save_dir.path_join("map_skirmish.save.json")
func map_save_path() -> String: return save_dir.path_join("campaign_map.save.json")

func _ready() -> void:
    if "--battle-alpha" in OS.get_cmdline_user_args():
        open_skirmish()
        return
    if skip_intro or "--skip-intro" in OS.get_cmdline_user_args() or OS.has_environment("SKIP_INTRO"):
        _show_main_menu()
        return
    var layer := CanvasLayer.new()
    layer.layer = 10
    add_child(layer)
    var intro := Intro.new()
    layer.add_child(intro)
    intro.finished.connect(func():
        layer.queue_free()
        _show_main_menu())

## True when a campaign save exists that still has a map to play.
func can_continue() -> bool:
    var path := campaign_save_path()
    if not FileAccess.file_exists(path): return false
    var save: Variant = JSON.parse_string(FileAccess.get_file_as_string(path))
    return save is Dictionary and not save.get("finished", false)

func _show_main_menu() -> void:
    if is_instance_valid(_menu_layer): _menu_layer.queue_free()
    _menu_layer = CanvasLayer.new()
    _menu_layer.layer = 20
    add_child(_menu_layer)
    var menu: Control = Menu.new()
    menu.can_load = can_continue()
    menu.message = campaign_error
    _menu_layer.add_child(menu)
    menu.finished.connect(_main_menu_action)

func _main_menu_action(result: Dictionary) -> void:
    match str(result.get("action", "")):
        "new":
            _menu_layer.queue_free()
            _start_new_expedition()
        "load":
            _menu_layer.queue_free()
            continue_campaign()
        "skirmish":
            _menu_layer.queue_free()
            open_skirmish()
        "map_skirmish":
            _menu_layer.queue_free()
            open_map_skirmish()
        "quit": get_tree().quit()

## Map skirmish setup: pick the map, the opponent and your side; Start plays it.
func open_map_skirmish() -> Control:
    _leave_map()
    if is_instance_valid(_skirmish_layer): _skirmish_layer.queue_free()
    _skirmish_layer = CanvasLayer.new()
    _skirmish_layer.layer = 10
    add_child(_skirmish_layer)
    var screen: Control = MapSkirmishSetup.new()
    screen.name = "MapSkirmishSetup"
    screen.can_load = FileAccess.file_exists(skirmish_save_path())
    _skirmish_layer.add_child(screen)
    screen.finished.connect(_map_skirmish_setup_done)
    return screen

func _map_skirmish_setup_done(result: Dictionary) -> void:
    _skirmish_layer.queue_free()
    match str(result.get("action", "")):
        "start": start_map_skirmish(str(result.map), str(result.get("encounters", "")), result.get("control", []))
        "load": load_map_skirmish()
        _: _show_main_menu()

func map_skirmish_setup() -> Control:
    return _skirmish_layer.get_node_or_null("MapSkirmishSetup") if is_instance_valid(_skirmish_layer) else null

## Starts a map skirmish on `map` (a res:// or absolute path) with the sides'
## control flags (["human", "ai"], ...). The adventure screen plays it.
func start_map_skirmish(map: String, encounters: String, control: Array, resume := "") -> void:
    _leave_map()
    bridge = null
    adventure = Adventure.instantiate()
    adventure.screens = screens
    adventure.game_root = self
    adventure.skirmish = {"map": map, "encounters": encounters, "control": control}
    adventure.save_path = skirmish_save_path()
    adventure.resume_save = resume
    adventure.get_node("Map").map_path = map
    screens.base = adventure
    add_child(adventure)
    move_child(adventure, 0)

## Resumes the saved map skirmish: the save names its map and who plays which side.
func load_map_skirmish() -> bool:
    var path := skirmish_save_path()
    var save: Variant = JSON.parse_string(FileAccess.get_file_as_string(path)) if FileAccess.file_exists(path) else null
    var setup: Variant = save.get("extra", {}).get("skirmish") if save is Dictionary and save.get("extra") is Dictionary else null
    if not setup is Dictionary or str(setup.get("map", "")).is_empty():
        campaign_error = "There is no saved map skirmish to load."
        _show_main_menu()
        return false
    start_map_skirmish(str(setup.map), str(setup.get("encounters", "")), setup.get("control", []), path)
    return true

## Battle skirmish: one battle, outside the campaign; its screen returns here.
func open_skirmish() -> Control:
    _leave_map()
    if is_instance_valid(_skirmish_layer): _skirmish_layer.queue_free()
    _skirmish_layer = CanvasLayer.new()
    _skirmish_layer.layer = 10
    add_child(_skirmish_layer)
    var screen: Control = Skirmish.new()
    screen.name = "Skirmish"
    _skirmish_layer.add_child(screen)
    screen.finished.connect(func(_result: Dictionary):
        _skirmish_layer.queue_free()
        _show_main_menu())
    return screen

func skirmish_screen() -> Control:
    return _skirmish_layer.get_node_or_null("Skirmish") if is_instance_valid(_skirmish_layer) else null

func _start_new_expedition() -> void:
    var layer := CanvasLayer.new()
    layer.layer = 10
    add_child(layer)
    var cutscene: Control = Intro.new()
    cutscene.slides = [
        {"image": "slide.09_fold", "lines": [
            "Sheep are dying in the folds at night, killed by dogs gone wrong.",
            "They foam at the mouth, and they no longer run from people."]},
        {"image": "slide.11_brothers", "lines": [
            "Your father sends his sons to hunt them down: Aldren, the heir, and you.",
            "At first light you ride out to the herdsman's fold."]}
    ]
    cutscene.show_title = false
    layer.add_child(cutscene)
    cutscene.finished.connect(func():
        layer.queue_free()
        new_campaign())

## Loads the campaign from its first map and starts that map.
func new_campaign() -> bool:
    _leave_map()
    bridge = _new_bridge()
    if bridge == null: return false
    var resolved := _resolve_campaign(campaign_path)
    if resolved.is_empty(): return _campaign_failed(campaign_error)
    var reply: Dictionary = JSON.parse_string(bridge.campaign_load(resolved, ProjectSettings.globalize_path("res://content/data")))
    if not reply.get("ok", false):
        return _campaign_failed("The campaign could not be loaded: %s" % str(reply.get("error", "unknown error")))
    _start_map(false, true)
    return true

## Continue: the campaign position, then the save taken on that map (if any).
func continue_campaign() -> bool:
    _leave_map()
    bridge = _new_bridge()
    if bridge == null: return false
    var reply: Dictionary = JSON.parse_string(bridge.campaign_load_save(ProjectSettings.globalize_path(campaign_save_path())))
    if not reply.get("ok", false):
        return _campaign_failed("The saved campaign could not be loaded: %s" % str(reply.get("error", "unknown error")))
    if reply.campaign.get("finished", false):
        return _campaign_failed("That campaign is already complete. Start a new expedition.")
    _read_campaign_source()
    _start_map(true)
    return true

## Called by the adventure once a map's ending has been read and the campaign
## has moved on (step = the campaign_advance reply): a title card, then the map.
func next_map(step: Dictionary) -> void:
    var campaign: Dictionary = step.get("campaign", {})
    var map: Dictionary = campaign.get("map", {}) if campaign.get("map") is Dictionary else {}
    _leave_map()
    _card_layer = CanvasLayer.new()
    _card_layer.layer = 15
    add_child(_card_layer)
    var card: Control = TitleCard.new()
    card.name = "TitleCard"
    var chapter: Variant = campaign.get("chapter")
    card.chapter_title = str(chapter.get("title", "")) if chapter is Dictionary else ""
    card.map_title = str(map.get("title", ""))
    card.new_chapter = bool(step.get("new_chapter", false))
    card.prophecy = _prophecy_for(str(map.get("id", "")))
    _card_layer.add_child(card)
    card.finished.connect(func(_result: Dictionary):
        _card_layer.queue_free()
        _start_map(false))

func title_card() -> Control:
    return _card_layer.get_node_or_null("TitleCard") if is_instance_valid(_card_layer) else null

## Back to the main menu (after the last map, or from the game menu).
func return_to_menu() -> void:
    _leave_map()
    _show_main_menu()

func open_game_menu() -> void:
    if screens.depth() > 0: return
    var menu: Control = Menu.new()
    menu.in_game = true
    menu.can_load = FileAccess.file_exists(skirmish_save_path()) if _in_map_skirmish() else can_continue()
    screens.push(menu, _game_menu_action)

func _in_map_skirmish() -> bool:
    return is_instance_valid(adventure) and not adventure.skirmish.is_empty()

func _game_menu_action(result: Dictionary) -> void:
    match str(result.get("action", "")):
        "save": adventure.save_game()
        "load":
            if _in_map_skirmish(): adventure.load_game()
            else: continue_campaign()
        "main_menu": return_to_menu()
        "quit": get_tree().quit()

func _start_map(resume: bool, announce_quest := false) -> void:
    var current: Dictionary = JSON.parse_string(bridge.campaign_current())
    var map: Dictionary = current.get("campaign", {}).get("map", {}) if current.get("campaign", {}).get("map") is Dictionary else {}
    if map.is_empty():
        _campaign_failed("The campaign has no map to start.")
        return
    adventure = Adventure.instantiate()
    adventure.screens = screens
    adventure.game_root = self
    adventure.campaign = bridge
    adventure.campaign_map = map
    adventure.save_path = map_save_path()
    adventure.campaign_save_path = campaign_save_path()
    if resume: adventure.resume_save = map_save_path()
    adventure.get_node("Map").map_path = str(map.map)
    screens.base = adventure
    add_child(adventure)
    move_child(adventure, 0)
    if announce_quest and adventure.adventure != null:
        var quests: Array = adventure.state.get("quests", [])
        if not quests.is_empty():
            adventure.notice.text = "Quest log updated: %s. Press Q to view." % str(quests[0].get("title", "a new task"))

func _leave_map() -> void:
    screens.clear()
    if is_instance_valid(adventure):
        adventure.queue_free()
    adventure = null
    screens.base = null
    if is_instance_valid(_card_layer): _card_layer.queue_free()

func _new_bridge() -> RefCounted:
    if not ClassDB.class_exists("UmmAdventure"):
        _campaign_failed("Native adventure rules are missing. Rebuild with ./scripts/run_godot.sh.")
        return null
    campaign_error = ""
    return ClassDB.instantiate("UmmAdventure")

func _campaign_failed(message: String) -> bool:
    campaign_error = message
    push_warning(message)
    _show_main_menu()
    return false

## Writes a copy of the campaign whose map files are absolute paths to the
## staged content, and returns its OS path ("" with campaign_error set).
## Repo campaigns name maps relative to data/ ("maps/x.json"); the staged copy
## lives in content/data while the maps are staged to content/maps.
func _resolve_campaign(path: String) -> String:
    if not FileAccess.file_exists(path):
        campaign_error = "The campaign file %s is missing. Run ./scripts/run_godot.sh to stage data/campaign.json." % path
        return ""
    var source: Variant = JSON.parse_string(FileAccess.get_file_as_string(path))
    if not source is Dictionary:
        campaign_error = "The campaign file %s is not valid JSON." % path
        return ""
    _campaign_source = source.duplicate(true)
    var base := path.get_base_dir()
    for chapter in source.get("chapters", []):
        for map in chapter.get("maps", []):
            for key in ["map", "encounters", "triggers"]:
                var file := str(map.get(key, ""))
                if file.is_empty() or file.is_absolute_path(): continue
                for candidate in [base.path_join(file), "res://content".path_join(file), "res://content/maps".path_join(file.get_file())]:
                    if FileAccess.file_exists(candidate):
                        file = ProjectSettings.globalize_path(candidate)
                        break
                map[key] = file
    var resolved := save_dir.path_join("campaign.resolved.json")
    var out := FileAccess.open(resolved, FileAccess.WRITE)
    if out == null:
        campaign_error = "Cannot write %s." % resolved
        return ""
    out.store_string(JSON.stringify(source, "  "))
    out.close()
    return ProjectSettings.globalize_path(resolved)

func _read_campaign_source() -> void:
    var source := save_dir.path_join("campaign.resolved.json")
    var parsed: Variant = JSON.parse_string(FileAccess.get_file_as_string(source)) if FileAccess.file_exists(source) else null
    if parsed is Dictionary: _campaign_source = parsed

## The campaign's chapter ids in play order (the world screen reads how far
## the campaign has come from them).
func chapter_ids() -> Array:
    return _campaign_source.get("chapters", []).map(func(chapter): return str(chapter.get("id", "")))

func _prophecy_for(map_id: String) -> String:
    for chapter in _campaign_source.get("chapters", []):
        for map in chapter.get("maps", []):
            if str(map.get("id", "")) == map_id: return str(map.get("prophecy", ""))
    return ""
