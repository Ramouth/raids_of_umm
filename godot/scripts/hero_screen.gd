extends Control
## Hero (H): the commander's paper doll (HoMM3). Seven slots around the
## commander; what is worn helps every troop stack in the army. Unworn items
## wait in the backpack. Click a backpack item to wear it, a worn one to take
## it off; cursed items will not come off. Keepsakes (a dog tag, a letter)
## are kept to be read, never worn: click one to read it.

signal finished(result: Dictionary)

const SLOTS := {   # slot -> [label, position on the doll]
    "helm": ["Helm", Vector2(250, 0)],
    "amulet": ["Amulet", Vector2(420, 70)],
    "weapon": ["Weapon", Vector2(40, 150)],
    "armor": ["Armour", Vector2(420, 170)],
    "trinket1": ["Trinket", Vector2(40, 260)],
    "trinket2": ["Trinket", Vector2(420, 270)],
    "boots": ["Boots", Vector2(250, 370)],
}
const TEXT := Color("e8d8b8")
const DIM := Color("9a8468")
const GOLD := Color("f0c870")
const CURSED := Color("e0806a")

var host: Node   # desert.gd: state, item_defs, equip(), unequip()
var _doll: Control
var _pack: VBoxContainer
var _bonus: Label
const POWERS := {
    "item_march": ["March  +2 moves", "Gain 2 movement today.", "March gives +2 movement."],
    "item_ward": ["Scout  7 hexes", "Chart terrain within 7 hexes.", "Ward gives +4 defence."],
    "item_rally": ["Gather supplies", "Gain 1 wood and 1 stone.", "Rally gives +4 attack."]
}
var _map_actions: HBoxContainer
var _message: Label
var _detail: RichTextLabel
var _keepsakes: VBoxContainer
var _detail_picture: TextureRect

func _ready() -> void:
    set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
    theme = host.get_node("HUD/Layout").theme
    _panel(Rect2(60, 40, 1160, 720))
    var heading := _label("THE COMMANDER", 24, Color("f3dfb0"))
    heading.position = Vector2(90, 58)
    add_child(heading)
    var progress: Dictionary = host.state.get("hero_progress", {})
    var riding: int = host.state.get("specials", []).filter(func(sc): return sc.get("stationed") == null).size()
    var sub := _label("Level %d  ·  %d XP  ·  Companions %d/%d  ·  Stacks %d/%d  ·  what the commander wears, the whole army feels" % [
        int(progress.get("level", 1)), int(progress.get("xp", 0)), riding, int(host.state.get("max_riding", 2)),
        host.state.get("army", []).size(), int(host.state.get("max_stacks", 5))], 14, Color("c8b08a"))
    sub.name = "Sub"
    sub.position = Vector2(90, 96)
    add_child(sub)

    _doll = Control.new()
    _doll.position = Vector2(90, 140)
    _doll.size = Vector2(600, 460)
    add_child(_doll)
    var figure := TextureRect.new()
    figure.texture = Art.texture("hero.portrait")
    figure.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST
    figure.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
    figure.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
    figure.position = Vector2(200, 80)
    figure.size = Vector2(200, 280)
    _doll.add_child(figure)

    _bonus = _label("", 16, GOLD)
    _bonus.position = Vector2(90, 612)
    _bonus.size = Vector2(600, 24)
    add_child(_bonus)

    var pack_title := _label("BACKPACK", 13, Color("ad854a"))
    pack_title.position = Vector2(730, 140)
    add_child(pack_title)
    var scroll := ScrollContainer.new()
    scroll.position = Vector2(730, 164)
    scroll.size = Vector2(460, 168)
    scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
    add_child(scroll)
    _pack = VBoxContainer.new()
    _pack.add_theme_constant_override("separation", 6)
    scroll.add_child(_pack)
    var keep_title := _label("KEEPSAKES  ·  kept to be read, never worn", 13, Color("ad854a"))
    keep_title.position = Vector2(730, 344)
    add_child(keep_title)
    var keep_scroll := ScrollContainer.new()
    keep_scroll.position = Vector2(730, 368)
    keep_scroll.size = Vector2(460, 92)
    keep_scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
    add_child(keep_scroll)
    _keepsakes = VBoxContainer.new()
    _keepsakes.name = "Keepsakes"
    _keepsakes.add_theme_constant_override("separation", 4)
    keep_scroll.add_child(_keepsakes)
    _detail_picture = TextureRect.new()
    _detail_picture.name = "DetailPicture"
    _detail_picture.position = Vector2(730, 476)
    _detail_picture.size = Vector2(120, 88)
    _detail_picture.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST
    _detail_picture.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
    _detail_picture.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
    _detail_picture.hide()
    add_child(_detail_picture)
    _detail = RichTextLabel.new()
    _detail.name = "Detail"
    _detail.bbcode_enabled = true
    _detail.position = Vector2(730, 476)
    _detail.size = Vector2(460, 206)
    _detail.add_theme_font_size_override("normal_font_size", 14)
    _detail.add_theme_color_override("default_color", TEXT)
    add_child(_detail)

    _map_actions = HBoxContainer.new()
    _map_actions.position = Vector2(90, 643)
    _map_actions.size = Vector2(600, 38)
    add_child(_map_actions)
    _message = _label("", 15, GOLD)
    _message.position = Vector2(90, 690)
    add_child(_message)
    var done := Button.new()
    done.name = "Done"
    done.text = "Done   Esc"
    done.position = Vector2(1020, 694)
    done.size = Vector2(170, 44)
    done.pressed.connect(func(): finished.emit({}))
    add_child(done)
    refresh()

func _unhandled_input(event: InputEvent) -> void:
    if event is InputEventKey and event.pressed and event.keycode in [KEY_ESCAPE, KEY_H]:
        finished.emit({})
        get_viewport().set_input_as_handled()

func refresh() -> void:
    var state: Dictionary = host.state
    for child in _doll.get_children():
        if child is Button: child.queue_free()
    var worn: Dictionary = state.get("equipped", {})
    for old in _map_actions.get_children():
        _map_actions.remove_child(old)
        old.queue_free()
    var used: bool = state.get("item_used_today", false)
    _map_actions.add_child(_label("Used today" if used else "Once a day", 14, DIM))
    var shown := {}
    for id in worn.values():
        if id == null: continue
        var item: Dictionary = host.item_defs.get(id, {})
        var power := str(item.get("power", ""))
        if not POWERS.has(power) or shown.has(power): continue
        shown[power] = true
        var action := Button.new()
        action.name = power
        action.text = POWERS[power][0]
        action.add_theme_font_size_override("font_size", 14)
        action.tooltip_text = "%s · %s" % [item.name, POWERS[power][1]]
        action.disabled = used
        action.pressed.connect(_use_item.bind(str(id), power))
        action.mouse_entered.connect(_describe.bind(str(id)))
        _map_actions.add_child(action)
    if shown.is_empty(): _map_actions.add_child(_label("Wear equipment to unlock map and battle powers.", 14, DIM))
    for slot in SLOTS:
        var id = worn.get(slot)
        var button := Button.new()
        button.name = slot
        button.position = SLOTS[slot][1]
        button.size = Vector2(150, 74)
        button.clip_text = true
        if id == null:
            button.text = "%s\n—" % SLOTS[slot][0]
            button.modulate = Color(1, 1, 1, 0.55)
        else:
            var item: Dictionary = host.item_defs.get(id, {"name": id})
            button.text = "%s\n%s" % [SLOTS[slot][0], item.name]
            if item.get("cursed", false): button.add_theme_color_override("font_color", CURSED)
            button.pressed.connect(take_off.bind(slot))
            button.mouse_entered.connect(_describe.bind(str(id)))
        _doll.add_child(button)
    for child in _pack.get_children(): child.queue_free()
    var pack: Array = state.get("backpack", [])
    if pack.is_empty(): _pack.add_child(_label("Nothing unworn. Items found on the road land here.", 14, DIM))
    for id in pack:
        var item: Dictionary = host.item_defs.get(id, {"name": id, "slot": "?"})
        var row := HBoxContainer.new()
        row.name = str(id)
        row.add_theme_constant_override("separation", 10)
        var name := _label("%s  ·  %s" % [item.name, _slot_name(str(item.get("slot", "")))], 14, CURSED if item.get("cursed", false) else TEXT)
        name.custom_minimum_size = Vector2(300, 0)
        name.mouse_filter = Control.MOUSE_FILTER_PASS
        name.mouse_entered.connect(_describe.bind(str(id)))
        row.add_child(name)
        var wear := Button.new()
        wear.name = "Wear"
        wear.text = "Wear"
        wear.pressed.connect(put_on.bind(str(id)))
        wear.mouse_entered.connect(_describe.bind(str(id)))
        row.add_child(wear)
        _pack.add_child(row)
    for child in _keepsakes.get_children(): child.queue_free()
    var keepsakes: Array = state.get("keepsakes", [])
    if keepsakes.is_empty(): _keepsakes.add_child(_label("Nothing yet. Things worth keeping turn up after battles and on the road.", 14, DIM))
    for keepsake in keepsakes:
        var read := Button.new()
        read.name = "Keepsake_" + str(keepsake.id)
        read.text = "%s  ·  read" % str(keepsake.name)
        read.alignment = HORIZONTAL_ALIGNMENT_LEFT
        read.pressed.connect(read_keepsake.bind(str(keepsake.id)))
        _keepsakes.add_child(read)
    var bonus: Dictionary = state.get("army_bonus", {})
    _bonus.text = "Every troop stack:  %+d attack   %+d defence   %+d speed" % [int(bonus.get("attack", 0)), int(bonus.get("defense", 0)), int(bonus.get("speed", 0))]

func _use_item(id: String, power: String) -> void:
    var reply: Dictionary = host.use_item(id)
    _message.text = "%s · %s" % [host.item_defs[id].name, POWERS[power][1]] if reply.get("ok", false) else str(reply.get("error", "Unavailable"))
    refresh()

func _slot_name(slot: String) -> String:
    return {"helm": "helm", "amulet": "amulet", "armor": "armour", "weapon": "weapon", "boots": "boots", "trinket": "trinket"}.get(slot, slot)

func _effects(item: Dictionary) -> String:
    var parts: Array[String] = []
    for effect in item.get("passiveEffects", []):
        parts.append("%+d %s" % [int(effect.amount), {"defense": "defence"}.get(str(effect.stat), str(effect.stat))])
    return ", ".join(parts)

func _describe(id: String) -> void:
    var item: Dictionary = host.item_defs.get(id, {})
    if item.is_empty(): return
    _show_text_only()
    var curse := "\n[color=#%s]Cursed: once worn, it will not come off.[/color]" % CURSED.to_html(false) if item.get("cursed", false) else ""
    _detail.text = "[b][color=#%s]%s[/color][/b]  (%s)\n%s\n[color=#%s]For every troop stack: %s[/color]%s" % [
        GOLD.to_html(false), item.name, _slot_name(str(item.get("slot", ""))), item.get("description", ""),
        GOLD.to_html(false), _effects(item) if not _effects(item).is_empty() else "no passive bonus", curse]
    var power := str(item.get("power", ""))
    if POWERS.has(power):
        _detail.append_text("\n\n[b]Map[/b] · %s One item per day.\n[b]Battle[/b] · %s Affects the acting troop and allies within 2 hexes through their next turn. One item per army per battle. You can still act." % [POWERS[power][1], POWERS[power][2]])

## Shows a keepsake's picture, name and full text in the detail area.
func read_keepsake(id: String) -> bool:
    for keepsake in host.state.get("keepsakes", []):
        if str(keepsake.id) != id: continue
        _detail_picture.texture = Art.texture("item." + id)
        _detail_picture.show()
        _detail.position = Vector2(864, 476)
        _detail.size = Vector2(326, 206)
        _detail.text = "[b][color=#%s]%s[/color][/b]\n[color=#%s]Keepsake: kept to be read, never worn.[/color]\n\n%s" % [
            GOLD.to_html(false), str(keepsake.name), DIM.to_html(false), str(keepsake.text)]
        return true
    return false

func _show_text_only() -> void:
    _detail_picture.hide()
    _detail.position = Vector2(730, 476)
    _detail.size = Vector2(460, 206)

func put_on(id: String) -> bool:
    var reply: Dictionary = host.equip(id)
    _message.text = str(reply.get("error", "")) if not reply.get("ok", false) else "The commander wears the %s." % host.item_defs.get(id, {"name": id}).name
    refresh()
    return reply.get("ok", false)

func take_off(slot: String) -> bool:
    var reply: Dictionary = host.unequip(slot)
    _message.text = str(reply.get("error", "")) if not reply.get("ok", false) else "Back in the backpack."
    refresh()
    return reply.get("ok", false)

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
    add_child(panel)

func _label(text: String, size: int, color: Color) -> Label:
    var label := Label.new()
    label.text = text
    label.add_theme_font_size_override("font_size", size)
    label.add_theme_color_override("font_color", color)
    return label
