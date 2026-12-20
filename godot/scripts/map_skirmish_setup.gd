extends Control
## Map skirmish setup: which map, against whom, and which side you play.
## Lists every staged map whose JSON has a "skirmish" key. Emits
## finished({action: "start", map, encounters, control: [..], title}),
## finished({action: "load"}) to resume the saved skirmish, or {action: "back"}.

signal finished(result: Dictionary)

## Where the staged maps live (tests may point it elsewhere).
var maps_dir := "res://content/maps"
## True when a saved map skirmish exists (game.gd decides).
var can_load := false

var maps: Array = []          # [{path, encounters, title, sides: [{roster, town}]}]
var map_pick: OptionButton
var opponent_pick: OptionButton
var side_pick: OptionButton
var note: Label
var start_button: Button

func _ready() -> void:
	set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	var shade := ColorRect.new()
	shade.color = Color(0.025, 0.02, 0.015, 0.92)
	shade.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	add_child(shade)
	var center := CenterContainer.new()
	center.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	add_child(center)
	var panel := PanelContainer.new()
	panel.custom_minimum_size = Vector2(560, 0)
	var style := StyleBoxFlat.new()   # the adventure HUD's panel
	style.bg_color = Color(0.105, 0.085, 0.065, 0.98)
	style.border_color = Color(0.39, 0.29, 0.16)
	style.set_border_width_all(1)
	style.set_content_margin_all(22)
	panel.add_theme_stylebox_override("panel", style)
	center.add_child(panel)
	var body := VBoxContainer.new()
	body.add_theme_constant_override("separation", 12)
	panel.add_child(body)
	var title := Label.new()
	title.text = "MAP SKIRMISH"
	title.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	title.add_theme_font_size_override("font_size", 29)
	title.add_theme_color_override("font_color", Color("e6c27a"))
	body.add_child(title)
	var about := Label.new()
	about.text = "Two holds on one map. Take towns and mines, raise an army, and break the other side: a side is out when it holds no town and its hero is beaten."
	about.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	about.add_theme_font_size_override("font_size", 13)
	about.add_theme_color_override("font_color", Color("b99762"))
	body.add_child(about)
	maps = list_maps()
	map_pick = _row(body, "Map", "MapPick")
	for entry in maps:
		map_pick.add_item(str(entry.title))
		map_pick.set_item_metadata(map_pick.item_count - 1, str(entry.path))
	opponent_pick = _row(body, "Opponent", "OpponentPick")
	opponent_pick.add_item("Computer")
	opponent_pick.set_item_metadata(0, "ai")
	opponent_pick.add_item("Hotseat: two players, one screen")
	opponent_pick.set_item_metadata(1, "human")
	side_pick = _row(body, "You play", "SidePick")
	note = Label.new()
	note.name = "Note"
	note.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	note.add_theme_font_size_override("font_size", 13)
	note.add_theme_color_override("font_color", Color("c8b08a"))
	note.custom_minimum_size.y = 40
	body.add_child(note)
	map_pick.item_selected.connect(func(_i): _fill_sides())
	opponent_pick.item_selected.connect(func(_i): _update_note())
	side_pick.item_selected.connect(func(_i): _update_note())
	start_button = _button(body, "Start", "start")
	_button(body, "Load saved skirmish", "load").disabled = not can_load
	_button(body, "Back", "back")
	_fill_sides()
	if maps.is_empty():
		note.text = "No skirmish map is staged. Run ./scripts/run_godot.sh to copy data/maps into the game."
		start_button.disabled = true
	start_button.grab_focus.call_deferred()

func _row(parent: VBoxContainer, label: String, name_: String) -> OptionButton:
	var row := HBoxContainer.new()
	row.add_theme_constant_override("separation", 12)
	parent.add_child(row)
	var caption := Label.new()
	caption.text = label
	caption.custom_minimum_size.x = 110
	row.add_child(caption)
	var pick := OptionButton.new()
	pick.name = name_
	pick.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	pick.custom_minimum_size.y = 40
	row.add_child(pick)
	return pick

func _button(parent: VBoxContainer, text: String, action: String) -> Button:
	var button := Button.new()
	button.text = text
	button.name = "Action_" + action
	button.custom_minimum_size = Vector2(0, 46)
	button.pressed.connect(func(): _act(action))
	parent.add_child(button)
	return button

func _act(action: String) -> void:
	if action != "start":
		finished.emit({"action": action})
		return
	if maps.is_empty(): return
	finished.emit(choice())

## What Start would begin with the current picks.
func choice() -> Dictionary:
	var entry: Dictionary = maps[maxi(map_pick.selected, 0)]
	var opponent := str(opponent_pick.get_item_metadata(maxi(opponent_pick.selected, 0)))
	var mine := maxi(side_pick.selected, 0)
	var control: Array = []
	for i in entry.sides.size():
		control.append("human" if opponent == "human" or i == mine else "ai")
	return {"action": "start", "map": str(entry.path), "encounters": str(entry.encounters),
		"control": control, "title": str(entry.title)}

func _fill_sides() -> void:
	side_pick.clear()
	if maps.is_empty(): return
	var entry: Dictionary = maps[maxi(map_pick.selected, 0)]
	for side in entry.sides:
		side_pick.add_item("%s  ·  %s" % [faction_name(str(side.roster)), str(side.town)])
	_update_note()

func _update_note() -> void:
	if maps.is_empty(): return
	var entry: Dictionary = maps[maxi(map_pick.selected, 0)]
	var hotseat := str(opponent_pick.get_item_metadata(maxi(opponent_pick.selected, 0))) == "human"
	side_pick.disabled = hotseat
	var first := faction_name(str(entry.sides[0].roster)) if not entry.sides.is_empty() else ""
	if hotseat:
		var names: Array[String] = []
		for i in entry.sides.size(): names.append("Player %d plays %s" % [i + 1, faction_name(str(entry.sides[i].roster))])
		note.text = "%s. %s moves first. Between turns the screen is covered so the next player can take the seat." % [". ".join(names), first]
	else:
		var mine: Dictionary = entry.sides[maxi(side_pick.selected, 0)]
		note.text = "You play %s from %s; the computer plays the other side. %s first." % [
			faction_name(str(mine.roster)), str(mine.town), "You move" if side_pick.selected <= 0 else "The computer moves"]

static func faction_name(roster: String) -> String:
	return roster.capitalize() if not roster.is_empty() else "Unknown"

## Every staged map with a "skirmish" key: its title and the sides it names.
func list_maps() -> Array:
	var out: Array = []
	var dir := DirAccess.open(maps_dir)
	if dir == null: return out
	var files := Array(dir.get_files())
	files.sort()
	for file in files:
		if not str(file).ends_with(".json") or str(file).ends_with(".encounters.json") or str(file).ends_with(".triggers.json"): continue
		var path := maps_dir.path_join(file)
		var parsed: Variant = JSON.parse_string(FileAccess.get_file_as_string(path))
		if not parsed is Dictionary or not parsed.get("skirmish") is Dictionary: continue
		var sides: Array = []
		for side in parsed.skirmish.get("sides", []):
			var start: Array = side.get("start", [])
			var town := "the start"
			for object in parsed.get("objects", []):
				if start.size() == 2 and int(object.get("q", 999)) == int(start[0]) and int(object.get("r", 999)) == int(start[1]):
					town = str(object.get("name", town))
			sides.append({"roster": str(side.get("roster", "")), "town": town})
		if sides.size() < 2: continue
		var encounters := path.get_basename() + ".encounters.json"
		out.append({"path": path, "encounters": encounters if FileAccess.file_exists(encounters) else "",
			"title": str(parsed.get("name", file.get_basename().capitalize())), "sides": sides})
	return out
