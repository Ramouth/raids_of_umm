extends Control

signal cell_clicked(cell: Vector2i)
signal cell_right_clicked(cell: Vector2i)
## Emitted when the pointer enters a new hex; inside is false when it leaves the grid.
signal cell_hovered(cell: Vector2i, inside: bool)
## Every pointer motion over the board (board-local), for picking the side of attack.
signal pointer_moved(point: Vector2)
const Spell := preload("res://scripts/spell_fx.gd")
const FX := preload("res://scripts/battle_fx.gd")
const Figure := preload("res://scripts/battle_figure.gd")
const BattleArt := preload("res://scripts/battle_art.gd")
const FIELD := preload("res://themes/battle/valley.png")
const HEX := Vector2(80, 76)
const ORIGIN := Vector2(70, 70)
const PLAYER_COLOR := Color("789b88")
const ENEMY_COLOR := Color("bc7660")
const COMPANION_COLOR := Color("f7d580")
const DANGER_COLOR := Color("ff5a3c")
const PIN_COLOR := Color("ffb347")
## Rabies: the bite mark on a bitten stack, and the ring and tag of a mad one.
const MAD_COLOR := Color("e46ad2")
const INK := Color("16100a")
## Effect chips on a stack: a raised stat, a lowered one, any other effect.
const BONUS_COLOR := Color("8fd6a0")
const PENALTY_COLOR := Color("ff8f78")
const OTHER_COLOR := Color("d9b4ed")
## The hexes an aimed ability may be used on.
const TARGET_COLOR := Color("9464a0")
## An aura's reach is outlined in the colour of what it gives (aura_kind).
const AURA_COLORS := {"defence": Color("6fb7e8"), "attack": Color("f0a24a"), "speed": Color("efe58a"), "hinder": Color("c08ae0")}
const AURA_WORDS := {"defence": "defence", "attack": "attack or damage", "speed": "speed", "hinder": "weakens enemies"}
## What each style of special character does, in one line (the style word is the class's, from sc_classes.json).
const STYLE_HELP := {
    "defender": "makes the friends around it harder to hurt",
    "booster": "makes the friends around it hit harder or act sooner",
    "displacer": "pushes or pulls stacks out of their place",
    "changer": "changes the field itself: raises or removes obstacles"}
## The neighbour across each edge of hex_points (edge k runs from corner k to corner k + 1).
const EDGE_NEIGHBOURS := [Vector2i(1, 0), Vector2i(0, 1), Vector2i(-1, 1), Vector2i(-1, 0), Vector2i(0, -1), Vector2i(1, -1)]
## Where the effect chips sit: inside the stack's own hex, just above its count.
const CHIP_ROW := Vector2(0, 5)
const CHIP_SIZE := Vector2(20, 16)
const MAX_CHIPS := 3
## Control (docs/special_characters.md): the four conditions, each a word tag on the
## stack (above its chips) in its own palette colour, and what it does in plain words.
const OUTLINE := Color("352018")
const CONDITIONS := {
    "poisoned": {"tag": "POISON", "bg": Color("52732b"), "fg": Color("f0ffd0"), "rule": "takes 5 damage at each turn start, even outside the gas"},
    "slowed": {"tag": "SLOWED", "bg": Color("3a8080"), "fg": Color("eae0c0"), "rule": "walks at most 2 hexes"},
    "immobilized": {"tag": "IMMOBILE", "bg": Color("a04010"), "fg": Color("eae0c0"), "rule": "cannot walk; it can still strike and shoot"},
    "dazed": {"tag": "DAZED", "bg": Color("d4a030"), "fg": Color("352018"), "rule": "walks or strikes, not both"},
    "weakened": {"tag": "WEAK", "bg": Color("c080e0"), "fg": Color("352018"), "rule": "deals half damage"}}
const CONDITION_ROW := Vector2(0, -10)    # the lowest tag's centre; more stack upward
const CONDITION_TAG := Vector2(56, 12)
## A mark: the same target sign on the marked stack and on its marker, one colour per marker.
const MARK_COLORS := [Color("f8c840"), Color("80c8c0"), Color("c080e0"), Color("e87020")]
const MARK_SPOT := Vector2(-21, -27)
## Zones: tinted by side (as the stacks are), an icon by kind, and how many rounds are left.
const ZONE_ICON_COLORS := {"venom_gas": Color("c3ea69"), "death_cloud": Color("cda2ff"), "mire": Color("65d9ce"), "scree": Color("c2c8ce"), "fire": Color("e87020"), "thorns": Color("607840"), "spikes": Color("c8b888"), "other": Color("c080e0")}
var state: Dictionary = {}
var actors: Dictionary = {}
var locked := true
## An ability is being aimed: only `ability_targets` (the engine's legal hexes for it) are lit.
var ability_mode := false
var ability_targets: Array = []
var footprint: Array = []
var scatter_preview: Dictionary = {}
## True when the last left click held Shift or Ctrl (set route waypoints).
var modified_click := false
## Hover feedback set by the combat screen: the hex under the pointer, what a
## click there would do ("attack", "move", "blocked", ""), and a short
## forecast drawn above an attack target.
var hover_cell: Array = []
var hover_kind := ""
var hover_label := ""
## A stack highlighted from outside the board (initiative bar hover).
var highlight_key := ""
## Move-and-attack preview: the hex the active stack would strike from, and
## the walk there (cells after the start, ending on stand_cell).
var stand_cell: Array = []
var walk_path: Array = []
## Shot preview: [from, to] cells of the active shooter's line, and whether a
## stack blocks it (half damage).
var shot_line: Array = []
var shot_blocked := false
## Player-chosen route: waypoint cells (in order), and when set, the hexes
## still reachable after them (replaces the plain reachable area).
var waypoints: Array = []
var route_reach: Array = []
## Route drawn for a plain move hover (cells after the start).
var move_path: Array = []
## Flanking: standing hexes that would pin the hovered enemy, and (when the
## chosen side pins) the stand + the ally opposite, drawn as a pincer.
var pin_spots: Array = []
## Reaction fire the hovered move would draw: [[shooter cell, destination, blocked], …].
var reaction_lines: Array = []
var order_marks: Dictionary = {}   # Tactics: unit key -> place in the opening orders (1, 2, 3)
var pin_stand: Array = []
var pin_ally: Array = []
## Deployment: the stack picked up to be placed (its hex is ringed).
var place_key := ""
## Aiming an ability in two clicks: the target already chosen (ringed), while its
## second hex (where to strike from, where to slide it) is picked from ability_targets.
var ability_anchor: Array = []
## Free steps (Rally Blast, Parting Shot): the stacks that may still step, and the one chosen.
var step_keys: Array = []
var step_key := ""
## Obstacle hit points as they fall during an animation (cell -> hp), until the next sync.
## Chips are drawn this much larger than the board, so they stay readable when
## a large field is scaled down to fit its panel (set by the combat screen).
var mark_scale := 1.0
var _obstacle_hp: Dictionary = {}
## Zones laid or gone during an animation, until the next sync brings the engine's list.
var _placed_zones: Array = []
var _gone_zones: Dictionary = {}   # zone id -> true
## Obstacles an ability raised or removed during an animation, until the next sync.
var _raised: Array = []          # [{cell, kind}]
var _removed: Dictionary = {}    # cell -> true
var _forecast: Label
## Drawn above the unit sprites (the pincer must not hide behind them).
var _overlay: Node2D

## Unit art by unit id (shared sprites and placeholders come from the Art registry).
static func unit_texture(id: String) -> Texture2D:
    return Art.battle_unit(id)

static func cell_point(cell: Array) -> Vector2:
    return ORIGIN + Vector2(float(cell[0]) * 60.0, (float(cell[1]) + float(cell[0]) * 0.5) * 76.0)

static func hex_points(center: Vector2) -> PackedVector2Array:
    var points := PackedVector2Array()
    for corner in range(6):
        var angle := float(corner) * TAU / 6.0
        points.append(center + Vector2(cos(angle) * HEX.x / 2, sin(angle) * HEX.y / sqrt(3.0)))
    return points

var _mist := GradientTexture2D.new()

func _ready() -> void:
    _mist.width = 64
    _mist.height = 64
    _mist.fill = GradientTexture2D.FILL_RADIAL
    _mist.fill_from = Vector2(0.5, 0.5)
    _mist.fill_to = Vector2(1.0, 0.5)
    _mist.gradient = Gradient.new()
    _mist.gradient.colors = PackedColorArray([Color.WHITE, Color(1,1,1,0)])
    texture_filter = CanvasItem.TEXTURE_FILTER_LINEAR_WITH_MIPMAPS
    _overlay = Node2D.new()
    _overlay.z_index = 15
    _overlay.draw.connect(_draw_pincer)
    _overlay.draw.connect(_draw_zone_plates)
    _overlay.draw.connect(_draw_scatter)
    add_child(_overlay)
    mouse_default_cursor_shape = Control.CURSOR_ARROW
    gui_input.connect(_clicked)
    mouse_exited.connect(func():
        if not hover_cell.is_empty():
            hover_cell = []
            cell_hovered.emit(Vector2i.ZERO, false))

## Battlefield size in hexes (the layout's width x height; the open field is 11 x 5).
func grid_width() -> int:
    return int(state.get("width", 11))

func grid_height() -> int:
    return int(state.get("height", 5))

## Every hex of the battlefield, as axial [q, r] cells (columns of offset rows).
func grid_cells() -> Array:
    var out := []
    for col in range(grid_width()):
        for row in range(grid_height()):
            out.append([col, row - (col - (col & 1)) / 2])
    return out

## The board's unscaled size for this layout: 750 x 450 for the 11 x 5 field.
func natural_size() -> Vector2:
    return Vector2(maxf(750.0, (grid_width() - 1) * 60.0 + 150.0), maxf(450.0, (grid_height() - 0.5) * 76.0 + 108.0))

func cell_at(point: Vector2) -> Array:
    for cell in grid_cells():
        if Geometry2D.is_point_in_polygon(point, hex_points(cell_point(cell))):
            return cell
    return []

func _clicked(event: InputEvent) -> void:
    if event is InputEventMouseMotion:
        pointer_moved.emit(event.position)
        var cell := cell_at(event.position)
        if cell != hover_cell:
            hover_cell = cell
            cell_hovered.emit(Vector2i(cell[0], cell[1]) if not cell.is_empty() else Vector2i.ZERO, not cell.is_empty())
        return
    if event is InputEventMouseButton and event.pressed and event.button_index in [MOUSE_BUTTON_LEFT, MOUSE_BUTTON_RIGHT]:
        var cell := cell_at(event.position)
        if cell.is_empty(): return
        if event.button_index == MOUSE_BUTTON_LEFT:
            modified_click = event.shift_pressed or event.ctrl_pressed or event.meta_pressed
            cell_clicked.emit(Vector2i(cell[0], cell[1]))
            modified_click = false
        else: cell_right_clicked.emit(Vector2i(cell[0], cell[1]))
        accept_event()

## Updates hover feedback and the pointer shape (sword-like cross for attacks).
func set_hover(kind: String, label: String) -> void:
    hover_kind = kind
    hover_label = label
    mouse_default_cursor_shape = {"attack": Control.CURSOR_CROSS, "move": Control.CURSOR_POINTING_HAND,
        "blocked": Control.CURSOR_FORBIDDEN}.get(kind, Control.CURSOR_ARROW)
    queue_redraw()

## Obstacles: trees of the layout and the player's fieldworks, each with an
## hp bar once it has been hit. (Older states without "obstacles" list only fieldworks.)
func _draw_obstacles() -> void:
    var pieces: Array = state.get("obstacles", state.get("fieldworks", [])) + _raised
    for piece in pieces:
        var cell := Vector2i(int(piece.cell[0]), int(piece.cell[1]))
        if _removed.has(cell): continue
        var hp := int(_obstacle_hp.get(cell, piece.get("hp", 0)))
        var max_hp := int(piece.get("max_hp", 0))
        if max_hp > 0 and hp <= 0: continue   # cut down during this animation
        var at := cell_point(piece.cell)
        if piece.kind == "tree": _draw_tree(at)
        else: _draw_fieldwork(at, str(piece.kind), piece.get("fieldwork", true))
        if max_hp > 0 and hp < max_hp: _draw_hp_bar(at, float(hp) / float(max_hp))

func _draw_tree(at: Vector2) -> void:
    draw_ellipse_shadow(at)
    draw_texture_rect(BattleArt.sprite("acacia"), Rect2(at + Vector2(-33,-45), Vector2(66,66)), false)

func _draw_hp_bar(at: Vector2, ratio: float) -> void:
    var bar := Rect2(at + Vector2(-20, 20), Vector2(40, 6))
    draw_rect(bar, Color("16100a"))
    var fill := Color("8fb36a") if ratio > 0.5 else (Color("d9a54a") if ratio > 0.25 else Color("c8553d"))
    draw_rect(Rect2(bar.position + Vector2(1, 1), Vector2(38.0 * clampf(ratio, 0.0, 1.0), 4)), fill)

## The player's barricade or stakes, ringed in gold (built before the battle).
func _draw_fieldwork(at: Vector2, kind: String, ringed := true) -> void:
    draw_ellipse_shadow(at)
    if kind == "barricade":
        draw_texture_rect(BattleArt.sprite("stakes"), Rect2(at + Vector2(-31,-39), Vector2(62,62)), false)
    else:
        for i in range(-2, 3):
            var foot := at + Vector2(i * 11, 14)
            draw_line(foot, foot + Vector2(9, -31), Color("beac86"), 5, true)
            draw_line(foot + Vector2(-4, -2), foot + Vector2(12, -10), Color("69583f"), 3, true)
    if not ringed: return
    var outline := hex_points(at)
    outline.append(outline[0])
    draw_polyline(outline, Color("d5b578"), 1.5, true)

func draw_ellipse_shadow(at: Vector2) -> void:
    var points := PackedVector2Array()
    for i in 24:
        var angle := i * TAU / 24.0
        points.append(at + Vector2(cos(angle) * 33, sin(angle) * 12 + 16))
    draw_colored_polygon(points, Color(0.02, 0.03, 0.03, 0.45))

func _draw() -> void:
    var field := Rect2(ORIGIN - Vector2(51, 61), Vector2((grid_width()-1)*60 + 102, (grid_height()-0.5)*76 + 116))
    draw_texture_rect(FIELD, field, false, Color("d9d3c9"))
    draw_rect(field.grow(-2), Color("36231d"), false, 4)
    draw_rect(field.grow(-5), Color("e2be79"), false, 1)
    for corner in [field.position, Vector2(field.end.x, field.position.y), field.end, Vector2(field.position.x, field.end.y)]:
        var inward: Vector2 = (field.get_center() - corner).sign()
        var gem: Vector2 = corner + inward * 11
        draw_circle(gem, 6, Color("412b20"))
        draw_circle(gem, 4, Color("e5bd70"))
        draw_circle(gem, 2, Color("1e5352"))
    var deploying: bool = state.get("deploying", false)
    var placing: bool = deploying and state.get("unit_placement", deploying)
    var stock: Dictionary = state.get("fieldwork_stock", {})
    var building: bool = deploying and int(stock.get("barricade", 0)) + int(stock.get("stakes", 0)) > 0
    var deploy_zone: Array = state.get("deploy_zone", [])
    var work_zone: Array = state.get("fieldwork_zone", [])
    for cell in grid_cells():
        var col: int = cell[0]
        var row: int = int(cell[1]) + (col - (col & 1)) / 2
        var points := hex_points(cell_point(cell))
        var fill := Color("50362a20") if (col + row) % 2 else Color("ffdf9410")
        # Before battle: where your stacks may stand (green), where fieldworks may go (ochre).
        if building and cell in work_zone: fill = Color("efaf487d")
        if placing and cell in deploy_zone: fill = Color("1679629a") if not (building and cell in work_zone) else Color("568348a8")
        if not locked and _orders_open():
            if cell in _reach(): fill = Color("11745e88")
            if cell in state.get("attackable", []):
                # Enemies you can strike: red; obstacles you can break: a muted brown.
                fill = Color("7d4129ad") if cell in state.get("attackable_obstacles", []) else Color("b3281caa")
            if ability_mode:
                fill = Color(TARGET_COLOR, 0.74) if cell in ability_targets else Color("21243688")
        draw_colored_polygon(points, fill)
        points.append(points[0])
        draw_polyline(points, Color("35272387"), 1.4, true)
        var bevel := PackedVector2Array()
        for v in points: bevel.append(v.lerp(cell_point(cell), 0.052))
        draw_polyline(bevel, Color("ffe6af68"), 0.9, true)
        if fill.a > 0.5:
            draw_polyline(bevel, Color(fill.lightened(0.65), 0.82), 1.6, true)
    if not deploying: _draw_zones()
    var playing: bool = not locked and _orders_open()
    if playing and not step_keys.is_empty():
        # Free steps: every stack that may still step is ringed; the chosen one's hexes are lit.
        for unit in state.get("units", []):
            if not unit.key in step_keys or int(unit.count) <= 0: continue
            var centre := cell_point(unit.cell)
            var ring := hex_points(centre)
            if unit.key == step_key: draw_colored_polygon(ring, Color(Color("80c8c0"), 0.35))   # the one stepping now
            ring.append(ring[0])
            draw_polyline(ring, Color("80c8c0"), 3.0)
            if unit.key == step_key:
                var inner := PackedVector2Array()
                for p in ring: inner.append(centre + (p - centre) * 0.86)
                draw_polyline(inner, Color("fff0a0"), 2.0)
    if playing and ability_mode and not ability_anchor.is_empty():
        var anchor := hex_points(cell_point(ability_anchor))
        anchor.append(anchor[0])
        draw_polyline(anchor, Color("f8c840"), 3.0)
    if placing:
        # The deployment zone: one gold border round it, and a dot on every hex of it.
        _draw_perimeter(deploy_zone, COMPANION_COLOR, 3.0, 2.0)
        for cell in deploy_zone: draw_circle(cell_point(cell), 3.0, Color(COMPANION_COLOR, 0.8))   # under a stack's figure when the hex is taken
    elif playing and ability_mode:
        for cell in ability_targets:
            var lit := hex_points(cell_point(cell))
            lit.append(lit[0])
            draw_polyline(lit, Color("ffd9ff"), 2.5, true)
    elif playing:
        _draw_perimeter(_reach(), Color("b5e6c2"), 2.0, 2.0)   # how far the active stack can walk
    if playing and ability_mode and not footprint.is_empty():
        for cell in footprint:
            draw_colored_polygon(hex_points(cell_point(cell)), Color("ffbf4980"))
        _draw_perimeter(footprint, Color("ffdc73"), 4.0, 2.0)
    _draw_obstacles()
    _draw_companions()
    if not hover_cell.is_empty():
        var points := hex_points(cell_point(hover_cell))
        if playing and hover_kind == "move": draw_colored_polygon(points, Color(0.55, 0.85, 0.6, 0.28))
        points.append(points[0])
        var outline: Color = {"attack": Color("ff9d7a"), "move": Color("c9f0d2"), "blocked": Color("8a7a66")}.get(hover_kind, Color("e8d8b3"))
        draw_polyline(points, outline, 3.0 if hover_kind == "attack" else 2.0, true)
    if hover_kind == "attack":
        _draw_pins()
    if _overlay: _overlay.queue_redraw()
    if hover_kind == "attack" and not stand_cell.is_empty():
        _draw_walk()
    if hover_kind == "move" and not move_path.is_empty():
        _draw_route(move_path)
    if hover_kind in ["move", "attack"]:
        for line in reaction_lines:
            var from := cell_point(line[0])
            var to := cell_point(line[1])
            if line[2]: draw_dashed_line(from, to, Color(DANGER_COLOR, 0.8), 2.0, 8.0, true)
            else: draw_line(from, to, Color(DANGER_COLOR, 0.8), 2.0, true)
            draw_circle(to.lerp(from, 0.12), 5.0, DANGER_COLOR)
    _draw_waypoints()
    _draw_orders()
    if hover_kind == "attack" and shot_line.size() == 2:
        _draw_shot()
    for unit in state.get("units", []):
        if unit.count <= 0 or unit.get("hidden", false): continue
        var ring := ""
        if unit.key == state.get("active", "") and int(state.get("opening", 0)) == 0 and not state.get("deploying", false): ring = "active"
        elif unit.key == place_key and state.get("deploying", false): ring = "active"
        elif unit.key == highlight_key: ring = "highlight"
        if ring.is_empty(): continue
        var points := hex_points(cell_point(unit.cell))
        points.append(points[0])
        var ring_color := Color("f7d580") if ring == "active" else Color("ffffff")
        if ring == "active" and unit.get("mad", false): ring_color = MAD_COLOR
        if ring == "active" and state.get("skirmish") != null:
            var centre := cell_point(unit.cell)
            draw_colored_polygon(hex_points(centre), Color(ring_color, 0.18))
            var triangle := PackedVector2Array([centre + Vector2(-9, -42), centre + Vector2(9, -42), centre + Vector2(0, -30)])
            draw_colored_polygon(triangle, ring_color)
            draw_polyline(points, ring_color, 5.0, true)
        else:
            draw_polyline(points, ring_color, 3.0, true)
    _draw_danger()
    _draw_mark_lines()
    _place_forecast()

## A human may give the active stack an order now: the player's turn, or in a
## hotseat battle the turn of whichever side is up.
func _orders_open() -> bool:
    if state.get("hotseat", false): return state.get("human_turn", false)
    return state.get("player_turn", false)

## How far a stack's aura reaches: its unit type's, or its widest aura ability's.
static func aura_reach(unit: Dictionary) -> int:
    var reach := 0
    for area in aura_areas(unit): reach = maxi(reach, int(area.radius))
    return reach

## "+2 defence, +20% damage" for a status entry, an aura or any {attack, defense, speed, move, damage_pct}.
static func modifier_text(entry: Dictionary) -> String:
    var parts: Array[String] = []
    for item in [["attack", "attack", ""], ["defense", "defence", ""], ["speed", "speed", ""], ["move", "moves", ""], ["damage_pct", "damage", "%"], ["double_strike_pct", "double strike", "%"]]:
        var amount := int(entry.get(item[0], 0))
        if amount != 0: parts.append("%s%d%s %s" % ["+" if amount > 0 else "−", absi(amount), item[2], item[1]])
    return ", ".join(parts)

## What an aura is for, which picks its outline colour: "defence" | "attack" | "speed" | "hinder".
static func aura_kind(aura: Dictionary) -> String:
    var lowers := false
    for key in ["attack", "defense", "speed", "damage_pct"]:
        if int(aura.get(key, 0)) < 0: lowers = true
    if lowers or str(aura.get("affects", "friends")) == "foes": return "hinder"
    if int(aura.get("defense", 0)) > 0: return "defence"
    if int(aura.get("attack", 0)) > 0 or int(aura.get("damage_pct", 0)) > 0 or int(aura.get("double_strike_pct", 0)) > 0: return "attack"
    if int(aura.get("speed", 0)) > 0: return "speed"
    return "defence"

## "friends within 2 hexes: +2 defence" for an ability's `aura` (the engine's numbers).
static func aura_gives(aura: Dictionary) -> String:
    var who: String = {"friends": "friends", "foes": "enemies", "both": "every stack"}.get(str(aura.get("affects", "friends")), "friends")
    var radius := int(aura.get("radius", 0))
    var what := modifier_text(aura)
    return "%s within %d hex%s%s" % [who, radius, "" if radius == 1 else "es", (": " + what) if not what.is_empty() else ""]

## Every aura a stack carries: [{name, radius, kind, gives}] (its unit type's, then its aura abilities).
static func aura_areas(unit: Dictionary) -> Array:
    var out: Array = []
    if int(unit.get("aura_radius", 0)) > 0:
        var own := {"affects": "friends", "defense": int(unit.get("aura_defense", 0)), "radius": int(unit.aura_radius)}
        out.append({"name": "Aura", "radius": int(unit.aura_radius), "kind": "defence", "gives": aura_gives(own)})
    for ability in unit.get("ability_list", []):
        if str(ability.get("kind", "")) != "aura": continue
        var aura: Dictionary = ability.get("aura", {}).duplicate()
        if int(aura.get("radius", 0)) <= 0: aura["radius"] = int(ability.get("radius", 0))
        if int(aura.radius) <= 0: continue
        out.append({"name": str(ability.get("name", ability.get("id", "Aura"))), "radius": int(aura.radius), "kind": aura_kind(aura), "gives": aura_gives(aura)})
    return out

## What changes a stack's numbers right now, one chip per stat raised or lowered:
## [{code: "D+", sign: 1 | -1 | 0, text: "defence raised"}]. Auras, statuses and
## the Defend stance all count; a status that changes no number gets its initials.
## The numbers themselves are in the inspector.
static func effect_chips(unit: Dictionary) -> Array:
    var up := {}
    var down := {}
    var others: Array = []
    for item in [["D", "aura_bonus"], ["A", "aura_attack"], ["S", "aura_speed"], ["%", "aura_damage_pct"]]:
        var amount := int(unit.get(item[1], 0))
        if amount > 0: up[item[0]] = true
        elif amount < 0: down[item[0]] = true
    for entry in unit.get("statuses", []):
        var any := false
        for item in [["D", "defense"], ["A", "attack"], ["S", "speed"], ["M", "move"], ["%", "damage_pct"]]:
            var amount := int(entry.get(item[1], 0))
            if amount > 0: up[item[0]] = true
            elif amount < 0: down[item[0]] = true
            any = any or amount != 0
        if not any and str(entry.get("condition", "")).is_empty():   # conditions and marks have their own badges
            var title := str(entry.get("name", entry.get("id", "?")))
            others.append({"code": title.substr(0, 1).to_upper() + title.substr(1, 1).to_lower(), "sign": 0, "text": title})
    if unit.get("defending", false): up["D"] = true
    var words := {"D": "defence", "A": "attack", "S": "speed", "M": "moves", "%": "damage"}
    var out: Array = []
    for code in ["D", "A", "S", "M", "%"]:
        if up.has(code): out.append({"code": code + "+", "sign": 1, "text": words[code] + " raised"})
        if down.has(code): out.append({"code": code + "−", "sign": -1, "text": words[code] + " lowered"})
    out.append_array(others)
    return out

## The chips now on stack `key`, as their texts ("D+", "A−", ...).
func chip_texts(key: String) -> Array:
    var actor: Node2D = actors.get(key)
    return actor.get_node("Effects").get_meta("codes", []) if actor != null else []

## Rebuilds a stack's chip row: centred on the stack, inside its own hex, never
## more than MAX_CHIPS wide (the last one then says how many more there are).
func _set_chips(actor: Node2D, chips: Array) -> void:
    var row: Node2D = actor.get_node("Effects")
    for child in row.get_children():
        row.remove_child(child)
        child.queue_free()
    var shown: Array = chips.duplicate()
    if shown.size() > MAX_CHIPS:
        shown = shown.slice(0, MAX_CHIPS - 1)
        shown.append({"code": "+%d" % (chips.size() - shown.size()), "sign": 0, "text": "more effects"})
    var codes: Array = []
    for chip in chips: codes.append(str(chip.code))
    row.set_meta("codes", codes)
    row.scale = Vector2.ONE * mark_scale
    var width := shown.size() * CHIP_SIZE.x + maxi(0, shown.size() - 1) * 1.0
    for index in shown.size():
        var chip: Dictionary = shown[index]
        var colour: Color = BONUS_COLOR if int(chip.sign) > 0 else (PENALTY_COLOR if int(chip.sign) < 0 else OTHER_COLOR)
        var plate := Panel.new()
        plate.name = "Chip%d" % index
        plate.mouse_filter = Control.MOUSE_FILTER_IGNORE
        plate.position = Vector2(-width / 2.0 + index * (CHIP_SIZE.x + 1.0), -CHIP_SIZE.y / 2.0)
        plate.size = CHIP_SIZE
        var style := StyleBoxFlat.new()
        style.bg_color = colour
        style.border_color = INK
        style.set_border_width_all(1)
        plate.add_theme_stylebox_override("panel", style)
        var letter := Label.new()
        letter.text = str(chip.code)
        letter.mouse_filter = Control.MOUSE_FILTER_IGNORE
        letter.position = Vector2(0, -2)
        letter.size = CHIP_SIZE + Vector2(0, 4)
        letter.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
        letter.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
        letter.add_theme_font_size_override("font_size", 14)
        letter.add_theme_color_override("font_color", INK)
        plate.add_child(letter)
        row.add_child(plate)

## The chip row of stack `key` in board coordinates (for layout checks): Rect2() when it has none.
func chip_rect(key: String) -> Rect2:
    var actor: Node2D = actors.get(key)
    if actor == null: return Rect2()
    var row: Node2D = actor.get_node("Effects")
    if row.get_child_count() == 0: return Rect2()
    var first: Control = row.get_child(0)
    var last: Control = row.get_child(row.get_child_count() - 1)
    var box := Rect2(first.position, first.size).merge(Rect2(last.position, last.size))
    return Rect2(actor.position + row.position + box.position * row.scale, box.size * row.scale)

func set_mark_scale(value: float) -> void:
    mark_scale = value
    for actor in actors.values():
        for part in ["Effects", "Conditions", "Mark"]: actor.get_node(part).scale = Vector2.ONE * mark_scale

## The hexes the active stack can walk to (after its waypoints, when a route is being drawn).
func _reach() -> Array:
    return route_reach if not waypoints.is_empty() else state.get("reachable", [])

## One line round a set of hexes: only the edges whose far side is outside the set.
func _draw_perimeter(cells: Array, colour: Color, width: float, inset := 0.0, smooth := true) -> void:
    var inside := {}
    for cell in cells: inside[Vector2i(int(cell[0]), int(cell[1]))] = true
    for at in inside:
        var centre := cell_point([at.x, at.y])
        var points := hex_points(centre)
        for edge in 6:
            if inside.has(at + EDGE_NEIGHBOURS[edge]): continue
            draw_line(points[edge].move_toward(centre, inset), points[(edge + 1) % 6].move_toward(centre, inset), colour, width, smooth)

# ── Special-character tokens ──────────────────────────────────────────────────

## A stack's side colour: the same green or red as its count, its ring and its turn-order frame.
static func side_color(unit: Dictionary) -> Color:
    return PLAYER_COLOR if unit.get("player", false) else ENEMY_COLOR

## A class character with no picture of its own is drawn as a token (make_token).
static func uses_token(unit: Dictionary) -> bool:
    return not str(unit.get("sc_class", "")).is_empty() and not BattleArt.sprite(str(unit.get("id", ""))) and not Art.has_art("unit." + str(unit.get("id", "")))

## Use initials for multiword names so Brood Hunter and Brood Caller are distinct.
static func token_letters(unit: Dictionary) -> String:
    var title := str(unit.get("name", unit.get("id", "?"))).strip_edges()
    var words := title.split(" ", false)
    if words.size() > 1: return (words[0].left(1) + words[-1].left(1)).to_upper()
    return title.substr(0, 1).to_upper() + title.substr(1, 1).to_lower()

static func _disc(radius: float, colour: Color) -> Polygon2D:
    var points := PackedVector2Array()
    for step in 24: points.append(Vector2(cos(step * TAU / 24.0), sin(step * TAU / 24.0)) * radius)
    var disc := Polygon2D.new()
    disc.polygon = points
    disc.color = colour
    return disc

## The small sign of a class's style, drawn in the token's corner.
static func style_mark(style: String) -> PackedVector2Array:
    match style:
        "defender": return PackedVector2Array([Vector2(-5, -6), Vector2(5, -6), Vector2(5, 1), Vector2(0, 6), Vector2(-5, 1)])   # a shield
        "booster": return PackedVector2Array([Vector2(0, -6), Vector2(6, 1), Vector2(2, 1), Vector2(2, 6), Vector2(-2, 6), Vector2(-2, 1), Vector2(-6, 1)])   # an arrow up
        "displacer": return PackedVector2Array([Vector2(-7, 0), Vector2(-3, -4), Vector2(-3, -1.5), Vector2(3, -1.5), Vector2(3, -4), Vector2(7, 0), Vector2(3, 4), Vector2(3, 1.5), Vector2(-3, 1.5), Vector2(-3, 4)])   # an arrow both ways
        "changer": return PackedVector2Array([Vector2(0, -6), Vector2(6, 0), Vector2(0, 6), Vector2(-6, 0)])   # a diamond
    return PackedVector2Array()

## A special character's token: a disc in its side's colour, the first two letters
## of its class name, and its style's mark. Centred on (0, 0), 50 px across.
static func make_token(unit: Dictionary) -> Node2D:
    var side := side_color(unit)
    var token := Node2D.new()
    token.name = "Token"
    token.set_meta("letters", token_letters(unit))
    token.set_meta("side", "player" if unit.get("player", false) else "enemy")
    token.add_child(_disc(25.0, INK))
    token.add_child(_disc(23.0, side.lightened(0.25)))
    token.add_child(_disc(19.0, side.darkened(0.55)))
    var letters := Label.new()
    letters.name = "Letters"
    letters.text = token_letters(unit)
    letters.mouse_filter = Control.MOUSE_FILTER_IGNORE
    letters.position = Vector2(-25, -17)
    letters.size = Vector2(50, 32)
    letters.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
    letters.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
    letters.add_theme_font_size_override("font_size", 22)
    letters.add_theme_color_override("font_color", Color("f6ecd0"))
    letters.add_theme_color_override("font_outline_color", INK)
    letters.add_theme_constant_override("outline_size", 5)
    token.add_child(letters)
    var shape := style_mark(str(unit.get("style", "")))
    if not shape.is_empty():
        var badge := Node2D.new()
        badge.name = "Style"
        badge.position = Vector2(18, -18)
        badge.add_child(_disc(10.0, INK))
        badge.add_child(_disc(8.5, side.darkened(0.55)))
        var mark := Polygon2D.new()
        mark.polygon = shape
        mark.scale = Vector2.ONE * 0.85
        mark.color = Color("f6ecd0")
        badge.add_child(mark)
        token.add_child(badge)
    return token

static func _hex_distance(a: Array, b: Array) -> int:
    var dq: int = int(a[0]) - int(b[0])
    var dr: int = int(a[1]) - int(b[1])
    return (absi(dq) + absi(dr) + absi(dq + dr)) / 2

## Aura reach: each aura's area is outlined in the colour of what it gives
## (AURA_COLORS), with a faint wash of the same colour inside.
func _draw_companions() -> void:
    var by_key := {}
    for unit in state.get("units", []): by_key[unit.key] = unit
    if state.get("deploying", false): return   # stacks are still being placed: auras wait for the fight
    for unit in state.get("units", []):
        if int(unit.count) <= 0 or unit.get("hidden", false): continue
        var areas := aura_areas(unit)
        for index in areas.size():
            var area: Dictionary = areas[index]
            var colour: Color = AURA_COLORS.get(area.kind, COMPANION_COLOR)
            var cells: Array = []
            for cell in grid_cells():
                var d := _hex_distance(cell, unit.cell)
                if d > int(area.radius): continue
                cells.append(cell)
                if d > 0 and not ability_mode: draw_colored_polygon(hex_points(cell_point(cell)), Color(colour, 0.07))
            # One outline per aura, in the colour of what it gives; a second aura sits inside the first.
            _draw_perimeter(cells, Color(colour, 0.9), 2.5, 4.0 + 4.0 * index)

# ── Control: zones, conditions, marks ─────────────────────────────────────────

## Every zone on the field now: the engine's, plus those laid during the animation
## that is playing, minus those that went out.
func zones() -> Array:
    var out: Array = []
    for zone in state.get("zones", []) + _placed_zones:
        if not _gone_zones.has(int(zone.get("id", -1))): out.append(zone)
    return out

## The zones covering `cell`.
func zones_at(cell: Array) -> Array:
    var out: Array = []
    if cell.is_empty(): return out
    for zone in zones():
        for at in zone.get("cells", []):
            if int(at[0]) == int(cell[0]) and int(at[1]) == int(cell[1]):
                out.append(zone)
                break
    return out

## Every hex under a zone (for checks): [[q, r], ...].
func zone_cells() -> Array:
    var out: Array = []
    for zone in zones():
        for at in zone.get("cells", []): out.append([int(at[0]), int(at[1])])
    return out

## Which icon a zone kind gets: the kind is free text in the data ("fire", "bramble", ...).
static func zone_icon(kind: String) -> String:
    var word := kind.to_lower()
    if word in ["mire", "scree", "death_cloud", "venom_gas"]: return word
    for pair in [["fire", ["fire", "flame", "burn", "pot", "beacon"]], ["thorns", ["thorn", "bramble", "root", "grove", "vine"]],
            ["spikes", ["caltrop", "stake", "spike", "palisade"]]]:
        for stem in pair[1]:
            if stem in word: return pair[0]
    return "other"

static func zone_side_color(zone: Dictionary) -> Color:
    if zone.get("kind") == "death_cloud": return Color("8956bc")
    if zone.get("kind") == "venom_gas": return Color("839633")
    return PLAYER_COLOR if str(zone.get("side", "player")) == "player" else ENEMY_COLOR

func _process(_delta: float) -> void:
    for zone in state.get("zones", []):
        if zone.get("kind") in ["death_cloud", "venom_gas"]:
            queue_redraw()
            break

## A zone's hexes: a wash of its side's colour, one outline round it (no smoothing),
## and its kind's icon low in every hex.
func _draw_zones() -> void:
    for zone in zones():
        var tint := zone_side_color(zone)
        var cells: Array = zone.get("cells", [])
        for cell in cells:
            var centre := cell_point(cell)
            var inner := PackedVector2Array()
            for p in hex_points(centre): inner.append(centre + (p - centre) * 0.9)
            draw_colored_polygon(inner, Color(tint, 0.45))
            if zone.get("kind") in ["death_cloud", "venom_gas"]:
                var phase := Time.get_ticks_msec() * 0.0013 + centre.x + centre.y * 0.23
                var light := tint.lightened(0.52)
                for i in 9:
                    var angle := TAU * i / 9.0 + phase * 0.23
                    var puff := centre + Vector2.from_angle(angle) * (14.0 + 5.0 * sin(phase + i))
                    var radius := Vector2.ONE * (21.0 + 3.0 * sin(phase + 2.0 * i))
                    draw_texture_rect(_mist, Rect2(puff - radius, radius * 2), false, Color(tint.darkened(0.72), 0.93))
                    draw_texture_rect(_mist, Rect2(puff - radius * 0.78 + Vector2.UP * 8, radius * 1.56), false, Color(light, 0.49))
                    var age := fposmod(phase * 0.5 + i * 0.63, 1.0)
                    var mote := puff + Vector2.UP * age * 23
                    draw_circle(mote, 1.4, Color(light, sin(PI * age)), true, -1, true)
            _draw_zone_icon(centre + Vector2(0, 24), zone_icon(str(zone.get("kind", ""))), 1.0)
        _draw_perimeter(cells, OUTLINE, 4.0, 3.0, false)   # a dark edge first, so the line reads on any ground
        _draw_perimeter(cells, tint.lightened(0.45), 2.0, 3.0, false)

## The kind's sign, about 12 px tall, 1 px outline: a flame, three thorns, a caltrop, or a diamond.
func _draw_zone_icon(at: Vector2, icon: String, size_scale: float, canvas: CanvasItem = null) -> void:
    var on: CanvasItem = canvas if canvas != null else self
    var shapes: Array = []   # [points, fill]
    match icon:
        "death_cloud", "venom_gas":
            for offset in [Vector2(-4, 1), Vector2(4, 1), Vector2(0, -2)]:
                on.draw_circle(at + offset * size_scale, 4.0 * size_scale, ZONE_ICON_COLORS[icon])
        "mire":
            for y in [-3.0, 2.0]:
                shapes.append([[Vector2(-6, y), Vector2(-2, y - 2), Vector2(2, y), Vector2(6, y - 2), Vector2(6, y + 1), Vector2(2, y + 3), Vector2(-2, y + 1), Vector2(-6, y + 3)], ZONE_ICON_COLORS.mire])
        "scree":
            shapes.append([[Vector2(-7, 5), Vector2(-3, -5), Vector2(1, -6), Vector2(5, 5)], ZONE_ICON_COLORS.scree])
            shapes.append([[Vector2(0, 5), Vector2(4, -2), Vector2(7, 5)], ZONE_ICON_COLORS.scree])
        "fire":
            shapes.append([[Vector2(0, -7), Vector2(4, -2), Vector2(5, 2), Vector2(3, 5), Vector2(-3, 5), Vector2(-5, 2), Vector2(-3, -2), Vector2(-1, 0)], ZONE_ICON_COLORS.fire])
            shapes.append([[Vector2(0, -1), Vector2(2, 2), Vector2(1, 4), Vector2(-1, 4), Vector2(-2, 2)], Color("fff0a0")])
        "thorns":
            for x in [-5.0, 0.0, 5.0]:
                shapes.append([[Vector2(x, -6 + absf(x) * 0.4), Vector2(x + 2.5, 5), Vector2(x - 2.5, 5)], ZONE_ICON_COLORS.thorns])
        "spikes":
            shapes.append([[Vector2(0, -6), Vector2(1.5, -1.5), Vector2(6, 0), Vector2(1.5, 1.5), Vector2(0, 6), Vector2(-1.5, 1.5), Vector2(-6, 0), Vector2(-1.5, -1.5)], ZONE_ICON_COLORS.spikes])
        _:
            shapes.append([[Vector2(0, -6), Vector2(6, 0), Vector2(0, 6), Vector2(-6, 0)], ZONE_ICON_COLORS.other])
    for shape in shapes:
        var points := PackedVector2Array()
        for p in shape[0]: points.append(at + p * size_scale)
        on.draw_colored_polygon(points, shape[1])
        points.append(points[0])
        on.draw_polyline(points, OUTLINE, 1.0)

## Show the combined chance of impact or splash. Red marks exposed allies.
func _draw_scatter() -> void:
    if locked or not ability_mode or scatter_preview.is_empty(): return
    var font := get_theme_default_font()
    var friendly: Array = []
    for unit in state.units:
        if unit.count > 0 and not unit.get("hidden", false) and unit.side == state.active_side:
            friendly.append(unit.cell)
    for risk in scatter_preview.cells:
        var centre := cell_point(risk.cell)
        var chance := float(risk.direct + risk.splash) / float(scatter_preview.faces)
        var colour := Color("ffce72") if risk.direct > 0 else Color("e1cdff")
        if risk.cell in friendly: colour = Color("ff856c")
        var outline := hex_points(centre)
        _overlay.draw_colored_polygon(outline, Color(colour, 0.08 + 0.18 * chance))
        outline.append(outline[0])
        _overlay.draw_polyline(outline, colour, 3.5 if risk.cell == scatter_preview.target else 1.5, true)
        var plate := Rect2(centre + Vector2(-20, -32), Vector2(40, 17))
        _overlay.draw_rect(plate, INK)
        _overlay.draw_string(font, plate.position + Vector2(0, 13), "%d%%" % roundi(100 * chance), HORIZONTAL_ALIGNMENT_CENTER, 40, 12, colour)

## Above the stacks, on each zone's first free hex: its icon and how many rounds it
## still lasts, counting this one ("2" = this round and the next).
func _draw_zone_plates() -> void:
    if state.get("deploying", false): return
    var font := get_theme_default_font()
    var taken := {}
    for unit in state.get("units", []):
        if int(unit.count) > 0 and not unit.get("hidden", false): taken[Vector2i(int(unit.cell[0]), int(unit.cell[1]))] = true
    for zone in zones():
        var cells: Array = zone.get("cells", [])
        if cells.is_empty(): continue
        var spot: Array = cells[0]
        for cell in cells:
            if not taken.has(Vector2i(int(cell[0]), int(cell[1]))):
                spot = cell
                break
        var at := cell_point(spot) + Vector2(-15, -30)
        var plate := Rect2(at, Vector2(30, 15))
        _overlay.draw_rect(plate, OUTLINE)
        _overlay.draw_rect(plate.grow(-1), zone_side_color(zone).darkened(0.45))
        _draw_zone_icon(at + Vector2(8, 7.5), zone_icon(str(zone.get("kind", ""))), 0.85, _overlay)
        _overlay.draw_string(font, at + Vector2(16, 12), str(int(zone.get("rounds_left", 0)) + 1), HORIZONTAL_ALIGNMENT_LEFT, -1, 12, Color("f2e0a0"))

## The colour of marks made by `marker` (a unit key): one per marker, the same on both badges.
func mark_color(marker: String) -> Color:
    var keys: Array = []
    for unit in state.get("units", []):
        var by := str(unit.get("marked_by", ""))
        if not by.is_empty() and not by in keys: keys.append(by)
    keys.sort()
    var index := maxi(0, keys.find(marker))
    return MARK_COLORS[index % MARK_COLORS.size()]

## A thin dashed line from each marker to the stack it marked.
func _draw_mark_lines() -> void:
    var cells := {}
    for unit in state.get("units", []): cells[unit.key] = unit
    for unit in state.get("units", []):
        var by := str(unit.get("marked_by", ""))
        if by.is_empty() or int(unit.count) <= 0 or unit.get("hidden", false) or not cells.has(by) or int(cells[by].count) <= 0: continue
        var a := cell_point(cells[by].cell) + MARK_SPOT
        var b := cell_point(unit.cell) + MARK_SPOT
        draw_dashed_line(a, b, Color(mark_color(by), 0.8), 1.0, 5.0, false)

## What a stack carries now: its conditions (in CONDITIONS order), and its mark.
static func condition_names(unit: Dictionary) -> Array:
    var out: Array = []
    var held: Array = unit.get("conditions", [])
    for name in CONDITIONS:
        if name in held: out.append(name)
    return out

## The condition tags now on stack `key` ("SLOWED", "WEAK", ...).
func condition_tags(key: String) -> Array:
    var actor: Node2D = actors.get(key)
    return actor.get_node("Conditions").get_meta("tags", []) if actor != null else []

## "marked" when stack `key` wears a mark, "marker" when it marked someone, "" otherwise.
func mark_badge(key: String) -> String:
    var actor: Node2D = actors.get(key)
    if actor == null or not actor.get_node("Mark").visible: return ""
    return str(actor.get_node("Mark").get_meta("role", ""))

## Rebuilds a stack's condition tags: one word per condition, stacked upward from just
## above its effect chips.
func _set_conditions(actor: Node2D, names: Array) -> void:
    var row: Node2D = actor.get_node("Conditions")
    for child in row.get_children():
        row.remove_child(child)
        child.queue_free()
    var tags: Array = []
    for index in names.size():
        var info: Dictionary = CONDITIONS.get(names[index], {"tag": str(names[index]).to_upper(), "bg": OTHER_COLOR, "fg": INK})
        tags.append(info.tag)
        var plate := Panel.new()
        plate.name = "Tag%d" % index
        plate.mouse_filter = Control.MOUSE_FILTER_IGNORE
        plate.position = Vector2(-CONDITION_TAG.x / 2.0, -CONDITION_TAG.y / 2.0 - index * (CONDITION_TAG.y + 1.0))
        plate.size = CONDITION_TAG
        var style := StyleBoxFlat.new()
        style.bg_color = info.bg
        style.border_color = OUTLINE
        style.set_border_width_all(1)
        style.anti_aliasing = false
        plate.add_theme_stylebox_override("panel", style)
        var word := Label.new()
        word.text = info.tag
        word.mouse_filter = Control.MOUSE_FILTER_IGNORE
        word.position = Vector2(0, -3)
        word.size = CONDITION_TAG + Vector2(0, 6)
        word.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
        word.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
        word.add_theme_font_size_override("font_size", 10)
        word.add_theme_color_override("font_color", info.fg)
        plate.add_child(word)
        row.add_child(plate)
    row.set_meta("tags", tags)
    row.scale = Vector2.ONE * mark_scale

## The target sign: a ring with a dot, in the mark's colour, 1 px outline. `role`
## "marked" fills the ring; "marker" leaves it hollow round a dot of the same colour.
func _set_mark(actor: Node2D, role: String, colour: Color) -> void:
    var badge: Node2D = actor.get_node("Mark")
    badge.visible = not role.is_empty()
    badge.set_meta("role", role)
    if role.is_empty(): return
    badge.get_node("Ring").color = colour
    badge.get_node("Hole").color = Color("352018") if role == "marked" else colour.darkened(0.6)
    badge.get_node("Dot").color = colour
    badge.scale = Vector2.ONE * mark_scale

static func _mark_badge() -> Node2D:
    var badge := Node2D.new()
    badge.name = "Mark"
    badge.position = MARK_SPOT
    badge.z_index = 6
    var rim := _disc(8.0, Color("352018"))
    badge.add_child(rim)
    var ring := _disc(7.0, Color("f8c840"))
    ring.name = "Ring"
    badge.add_child(ring)
    var hole := _disc(4.5, Color("352018"))
    hole.name = "Hole"
    badge.add_child(hole)
    var dot := _disc(2.0, Color("f8c840"))
    dot.name = "Dot"
    badge.add_child(dot)
    badge.visible = false
    return badge

## A light flash on hexes (a zone laid, set off or gone out).
func flash_cells(cells: Array, colour: Color, duration: float) -> void:
    var flashes: Array = []
    for cell in cells:
        var flash := Polygon2D.new()
        flash.polygon = hex_points(cell_point(cell))
        flash.color = colour
        flash.z_index = 2
        add_child(flash)
        flashes.append(flash)
    if flashes.is_empty(): return
    var tween := create_tween().set_parallel()
    for flash in flashes: tween.tween_property(flash, "modulate:a", 0.0, duration)
    await tween.finished
    for flash in flashes: flash.queue_free()

## Red inner ring on every companion the enemy can reach next turn (drawn
## after the active/highlight rings so it is never hidden).
func _draw_danger() -> void:
    for unit in state.get("units", []):
        if int(unit.count) <= 0 or not unit.get("companion", false) or unit.get("threats", []).is_empty() or unit.get("hidden", false): continue
        var centre := cell_point(unit.cell)
        var points := PackedVector2Array()
        for p in hex_points(centre): points.append(centre + (p - centre) * 0.84)
        points.append(points[0])
        draw_polyline(points, DANGER_COLOR, 3.0, true)

func _active_cell() -> Array:
    for unit in state.get("units", []):
        if unit.key == state.get("active", ""): return unit.cell
    return []

## Dotted route from the active stack along `path`.
func _draw_route(path: Array) -> void:
    var start := _active_cell()
    if start.is_empty(): return
    var line := PackedVector2Array([cell_point(start)])
    for cell in path: line.append(cell_point(cell))
    draw_polyline(line, Color(0.75, 1.0, 0.8, 0.85), 3.0, true)
    for k in range(1, line.size()): draw_circle(line[k], 4.0, Color("c9f0d2"))

## Numbered gold markers on the chosen waypoints.
func _draw_waypoints() -> void:
    var font := get_theme_default_font()
    for i in waypoints.size():
        var at := cell_point(waypoints[i])
        draw_circle(at, 13.0, Color("16100a"))
        draw_circle(at, 11.0, COMPANION_COLOR)
        draw_string(font, at + Vector2(-5, 6), str(i + 1), HORIZONTAL_ALIGNMENT_CENTER, -1, 16, Color("16100a"))

## Tactics: a numbered gold badge on each stack given an opening order.
func _draw_orders() -> void:
    var font := get_theme_default_font()
    for unit in state.get("units", []):
        if not order_marks.has(unit.key): continue
        var at := cell_point(unit.cell) + Vector2(-22, -24)
        draw_circle(at, 13.0, Color("16100a"))
        draw_circle(at, 11.0, Color("f7d580"))
        draw_string(font, at + Vector2(-5, 6), str(order_marks[unit.key]), HORIZONTAL_ALIGNMENT_CENTER, -1, 16, Color("16100a"))

## Orange markers on every side that would pin the hovered enemy.
func _draw_pins() -> void:
    for cell in pin_spots:
        var centre := cell_point(cell)
        var points := PackedVector2Array()
        for p in hex_points(centre): points.append(centre + (p - centre) * 0.72)
        points.append(points[0])
        draw_polyline(points, Color(PIN_COLOR, 0.95), 2.5, true)

## Pincer over the sprites: two arrows closing on the target from opposite sides.
func _draw_pincer() -> void:
    if hover_kind != "attack" or pin_stand.is_empty() or pin_ally.is_empty() or hover_cell.is_empty(): return
    var t := cell_point(hover_cell) + Vector2(0, -20)
    for end in [pin_stand, pin_ally]:
        var from: Vector2 = cell_point(end) + Vector2(0, -20)
        var dir := (t - from).normalized()
        var tip := t - dir * 22.0
        _overlay.draw_line(from + dir * 14.0, tip, Color("16100a"), 7.0, true)
        _overlay.draw_line(from + dir * 14.0, tip, PIN_COLOR, 4.0, true)
        var head := PackedVector2Array([tip + dir * 12, tip + dir.orthogonal() * 9, tip - dir.orthogonal() * 9])
        _overlay.draw_colored_polygon(head, PIN_COLOR)

## Line of fire from the active shooter: gold if clear, red and dashed if a stack is in the way.
func _draw_shot() -> void:
    # Centre to centre: exactly the line the engine judges.
    var a := cell_point(shot_line[0])
    var b := cell_point(shot_line[1])
    if shot_blocked:
        draw_dashed_line(a, b, DANGER_COLOR, 3.0, 10.0, true)
    else:
        draw_line(a, b, Color(COMPANION_COLOR, 0.85), 3.0, true)

## Standing hex (sword side) and the dotted walk leading to it.
func _draw_walk() -> void:
    var active := {}
    for unit in state.get("units", []):
        if unit.key == state.get("active", ""): active = unit
    var points := hex_points(cell_point(stand_cell))
    draw_colored_polygon(points, Color(1.0, 0.72, 0.35, 0.35))
    points.append(points[0])
    draw_polyline(points, Color("ffd08a"), 3.0, true)
    if active.is_empty() or walk_path.is_empty(): return
    var line := PackedVector2Array([cell_point(active.cell)])
    for cell in walk_path: line.append(cell_point(cell))
    draw_polyline(line, Color(1.0, 0.85, 0.55, 0.85), 3.0, true)
    for k in range(1, line.size()):
        draw_circle(line[k], 5.0, Color("ffd08a"))
    # Arrowhead from the standing hex toward the target.
    var target := cell_point(hover_cell)
    var tip := cell_point(stand_cell).lerp(target, 0.42)
    var dir := (target - cell_point(stand_cell)).normalized()
    draw_colored_polygon(PackedVector2Array([tip + dir * 12, tip + dir.orthogonal() * 8, tip - dir.orthogonal() * 8]), Color("ffd08a"))

## Attack forecast box, kept above every sprite.
func _place_forecast() -> void:
    if _forecast == null:
        _forecast = Label.new()
        _forecast.z_index = 20
        _forecast.mouse_filter = Control.MOUSE_FILTER_IGNORE
        _forecast.add_theme_font_size_override("font_size", 15)
        _forecast.add_theme_color_override("font_color", Color("ffe3c4"))
        var style := StyleBoxFlat.new()
        style.bg_color = Color(0.08, 0.05, 0.03, 0.94)
        style.border_color = Color("ff9d7a")
        style.set_border_width_all(1)
        style.set_content_margin_all(5)
        _forecast.add_theme_stylebox_override("normal", style)
        add_child(_forecast)
    _forecast.visible = hover_kind == "attack" and not hover_label.is_empty() and not hover_cell.is_empty()
    if not _forecast.visible: return
    _forecast.text = hover_label
    _forecast.size = Vector2.ZERO
    var box := _forecast.get_combined_minimum_size()
    # Above, below, right or left of the target: the first spot that covers
    # neither the standing hex nor a pinning ally (and fits on the board).
    var t := cell_point(hover_cell)
    var avoid: Array = []
    for cell in [stand_cell, pin_stand, pin_ally]:
        if not cell.is_empty(): avoid.append(cell_point(cell))
    if shot_line.size() == 2:   # keep the line of fire (and whatever blocks it) in view
        for k in range(1, 8): avoid.append(cell_point(shot_line[0]).lerp(cell_point(shot_line[1]), k / 8.0))
    var spots := [t + Vector2(-box.x / 2, -84), t + Vector2(-box.x / 2, 46),
                  t + Vector2(44, -box.y / 2 - 20), t + Vector2(-44 - box.x, -box.y / 2 - 20)]
    var at: Vector2 = spots[0]
    for spot in spots:
        var rect := Rect2(spot, box).grow(18)
        var fits: bool = spot.x >= 0 and spot.y >= 0 and spot.x + box.x <= size.x and spot.y + box.y <= size.y
        if fits and not avoid.any(func(p: Vector2): return rect.has_point(p)):
            at = spot
            break
    _forecast.position = Vector2(clampf(at.x, 2, size.x - box.x - 2), clampf(at.y, 2, size.y - box.y - 2))

func _add_shadow(actor: Node2D, team_color: Color) -> void:
    var points := PackedVector2Array()
    for step in range(24):
        var angle := float(step) * TAU / 24.0
        points.append(Vector2(cos(angle) * 24, sin(angle) * 9))
    var shadow := Polygon2D.new()
    shadow.polygon = points
    shadow.color = Color("241921c9")
    actor.add_child(shadow)
    points.append(points[0])
    var ring := Line2D.new()
    ring.points = points
    ring.default_color = team_color.lightened(0.23)
    ring.width = 3.0
    ring.antialiased = true
    actor.add_child(ring)

func sync(snapshot: Dictionary) -> void:
    state = snapshot
    _obstacle_hp.clear()
    _raised.clear()
    _removed.clear()
    # A slot can be reused by a different recruit or change sides.
    var roster := {}
    for unit in state.units: roster[unit.key] = [unit.id, unit.player]
    for key in actors.keys():
        var previous: Node2D = actors[key]
        if roster.get(key) != previous.get_meta("roster"):
            previous.hide()
            previous.queue_free()
            actors.erase(key)
    for unit in state.units:
        if not actors.has(unit.key):
            var actor := Node2D.new()
            add_child(actor)
            actors[unit.key] = actor
            actor.set_meta("roster", roster[unit.key])
            # A class character is its side's colour all over; a campaign companion keeps its gold.
            var gold: bool = unit.get("companion", false) and str(unit.get("sc_class", "")).is_empty()
            _add_shadow(actor, COMPANION_COLOR if gold else side_color(unit))
            if uses_token(unit):
                var token := make_token(unit)
                token.position.y = -13   # the whole disc inside its own hex, clear of the count above
                token.scale = Vector2.ONE * 0.9
                actor.add_child(token)
            else:
                var sprite := Figure.new()
                var large := "giant" in str(unit.id) or str(unit.id) in ["ancient_treant", "forest_troll", "ancient_guardian"]
                var extent := 71.0 if large else (50.0 if str(unit.id) == "vein_grub" else 61.0)
                sprite.configure(unit.id, unit_texture(unit.id), extent, not unit.player)
                actor.add_child(sprite)
                actor.set_meta("art_id", unit.id)
            var badge := Label.new()
            badge.name = "Count"
            var plate := StyleBoxFlat.new()
            plate.bg_color = Color("102b2bea") if unit.player else Color("441f22ea")
            plate.border_color = side_color(unit).lightened(0.2)
            plate.set_corner_radius_all(7)
            plate.set_border_width_all(1)
            badge.add_theme_stylebox_override("normal", plate)
            badge.mouse_filter = Control.MOUSE_FILTER_IGNORE
            var hero: bool = unit.get("companion", false)
            badge.position = Vector2(-36 if hero else -23, 12)
            badge.size = Vector2(72 if hero else 46, 22)
            badge.add_theme_font_size_override("font_size", 12 if hero else 15)
            badge.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
            badge.add_theme_color_override("font_color", Color("b9e0cc") if unit.player else Color("ffb6a0"))
            badge.add_theme_color_override("font_outline_color", Color("16100a"))
            badge.add_theme_constant_override("outline_size", 6)
            badge.z_index = 4   # a count is never hidden under the figure of the stack next to it
            actor.add_child(badge)
            var shield := Polygon2D.new()
            shield.name = "Shield"
            shield.polygon = PackedVector2Array([Vector2(-8, -9), Vector2(8, -9), Vector2(8, 1), Vector2(0, 10), Vector2(-8, 1)])
            shield.color = COMPANION_COLOR
            shield.position = Vector2(30, -16)   # clear of the chip row
            shield.z_index = 5   # above neighbouring sprites and badges
            var rim := Line2D.new()
            rim.points = PackedVector2Array([Vector2(-8, -9), Vector2(8, -9), Vector2(8, 1), Vector2(0, 10), Vector2(-8, 1), Vector2(-8, -9)])
            rim.width = 2.0
            rim.default_color = Color("5a4424")
            shield.add_child(rim)
            shield.visible = false
            actor.add_child(shield)
            actor.add_child(_bite_mark())
            var effects := Node2D.new()   # the chip row: what raises or lowers this stack's numbers now
            effects.name = "Effects"
            effects.position = CHIP_ROW
            effects.z_index = 6
            actor.add_child(effects)
            var conditions := Node2D.new()   # word tags: slowed, immobilized, dazed, weakened
            conditions.name = "Conditions"
            conditions.position = CONDITION_ROW
            conditions.z_index = 6
            actor.add_child(conditions)
            actor.add_child(_mark_badge())
            var mad := Label.new()   # "MAD" beside the count on the turn madness takes it
            mad.name = "Mad"
            mad.text = "MAD"
            mad.mouse_filter = Control.MOUSE_FILTER_IGNORE
            mad.position = Vector2(15, 15)   # right of the head count, inside the hex
            mad.size = Vector2(30, 20)
            mad.add_theme_font_size_override("font_size", 14)
            mad.add_theme_color_override("font_color", MAD_COLOR)
            mad.add_theme_color_override("font_outline_color", Color("16100a"))
            mad.add_theme_constant_override("outline_size", 6)
            mad.z_index = 6
            mad.visible = false
            actor.add_child(mad)
        var node: Node2D = actors[unit.key]
        var figure := node.get_node_or_null("Sprite") as Figure
        if figure: figure.rest()
        node.position = cell_point(unit.cell)
        node.visible = unit.count > 0 and not unit.get("hidden", false)
        node.modulate = Color.WHITE
        # Before the battle stacks are still being placed: the chips wait for the fight.
        _set_chips(node, [] if state.get("deploying", false) or int(unit.count) <= 0 else effect_chips(unit))
        _set_conditions(node, [] if int(unit.count) <= 0 else condition_names(unit))
        var marked_by := str(unit.get("marked_by", ""))
        _set_mark(node, "marked" if not marked_by.is_empty() and int(unit.count) > 0 else "", mark_color(marked_by))
        node.set_meta("hp", int(unit.hp))
        node.set_meta("unit_hp", int(unit.unit_hp))
        node.set_meta("companion", unit.get("companion", false))
        node.get_node("Count").text = _badge(unit.get("companion", false), int(unit.hp), int(unit.unit_hp), int(unit.count))
        if unit.get("companion", false) and str(unit.get("sc_class", "")).is_empty(): node.get_node("Count").add_theme_color_override("font_color", COMPANION_COLOR)
        node.get_node("Shield").visible = false
        node.get_node("Bitten").visible = unit.get("bitten", false) and int(unit.count) > 0
        node.get_node("Mad").visible = unit.get("mad", false) and int(unit.count) > 0
    # A gold shield marks each stack guarding a companion (it takes half of the melee blows aimed at it).
    for unit in state.units:
        var guard: String = unit.get("bodyguard", "")
        if int(unit.count) > 0 and actors.has(guard): actors[guard].get_node("Shield").visible = true
        # The marker wears the same sign as the stack it marked (unless it is marked itself).
        var marker := str(unit.get("marked_by", ""))
        if int(unit.count) > 0 and actors.has(marker) and mark_badge(marker).is_empty():
            _set_mark(actors[marker], "marker", mark_color(marker))
    _placed_zones.clear()
    _gone_zones.clear()
    queue_redraw()
    if _overlay: _overlay.queue_redraw()

## Bite mark left of the head count: a dark wound with two fangs, rimmed in the madness colour.
static func _bite_mark() -> Node2D:
    var mark := Node2D.new()
    mark.name = "Bitten"
    mark.position = Vector2(-27, 26)
    mark.z_index = 5
    var disc := PackedVector2Array()
    for step in 12: disc.append(Vector2(cos(step * TAU / 12.0), sin(step * TAU / 12.0)) * 8.0)
    var wound := Polygon2D.new()
    wound.polygon = disc
    wound.color = Color("4a1018")
    mark.add_child(wound)
    var rim := Line2D.new()
    disc.append(disc[0])
    rim.points = disc
    rim.width = 2.0
    rim.default_color = MAD_COLOR
    mark.add_child(rim)
    for x in [-3.0, 3.0]:
        var fang := Polygon2D.new()
        fang.polygon = PackedVector2Array([Vector2(x - 2, -4), Vector2(x + 2, -4), Vector2(x, 3)])
        fang.color = Color("f3e6c4")
        mark.add_child(fang)
    mark.visible = false
    return mark

## Troops show their head count; a companion (one figure) shows its health.
## A button whose tooltip wraps: a long description (an ability's, a path's) is
## shown whole in a box 440 wide instead of on one line wider than the window.
class WrapTipButton extends Button:
    const TIP_WIDTH := 440.0
    func _make_custom_tooltip(for_text: String) -> Object:
        var longest := 0
        for line in for_text.split("\n"): longest = maxi(longest, line.length())
        if longest <= 60: return null   # short lines: the usual tooltip
        var label := Label.new()
        label.theme_type_variation = &"TooltipLabel"
        label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
        label.custom_minimum_size.x = TIP_WIDTH
        label.text = for_text
        return label

## The health the stack's badge shows now (the board counts it down as damage plays), or -1 with no such stack.
func shown_hp(key: String) -> int:
    return int(actors[key].get_meta("hp", -1)) if actors.has(key) else -1

static func _badge(companion: bool, hp: int, unit_hp: int, count: int) -> String:
    return "♥ %d/%d" % [hp, unit_hp] if companion else "× %d" % count

func float_text(actor: Node2D, message: String, color: Color, duration: float) -> void:
    await float_at(actor.position, message, color, duration)

func float_at(point: Vector2, message: String, color: Color, duration: float) -> void:
    var label := Label.new()
    label.mouse_filter = Control.MOUSE_FILTER_IGNORE
    label.text = message
    label.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
    label.z_index = 19
    label.size = Vector2(140, 44)
    label.position = point + Vector2(-70, -86)
    label.add_theme_font_size_override("font_size", 19)
    label.add_theme_color_override("font_color", color)
    label.add_theme_color_override("font_outline_color", Color("16100a"))
    label.add_theme_constant_override("outline_size", 6)
    add_child(label)
    var tween := create_tween().set_parallel()
    tween.tween_property(label, "position:y", label.position.y - 32, duration)
    tween.tween_property(label, "modulate:a", 0.0, duration)
    await tween.finished
    label.queue_free()

func _pulse(at: Vector2, tint: Color, radius: float, duration: float) -> void:
    var ring := Line2D.new()
    ring.position = at
    ring.z_index = 17
    ring.width = 3
    ring.default_color = tint
    for i in 41: ring.add_point(Vector2.from_angle(TAU * i / 40.0) * radius)
    add_child(ring)
    var wave := create_tween().set_parallel()
    wave.tween_property(ring, "scale", Vector2.ONE, duration).from(Vector2.ONE * 0.14).set_trans(Tween.TRANS_QUAD).set_ease(Tween.EASE_OUT)
    wave.tween_property(ring, "modulate:a", 0.0, duration)
    await wave.finished
    ring.queue_free()

func _release(actor: Node2D, figure: Figure, delta: Vector2) -> Vector2:
    var offset := Vector2(16, -26)
    if figure and figure.motion and figure.motion.release.x > 0:
        offset = figure.motion.release
    if delta.x < 0: offset.x *= -1
    return actor.position + offset

func _cast(actor: Node2D, target: Node2D, event: Dictionary, speed: float) -> void:
    var id := str(event.get("ability", "binding_thread"))
    var tint := Spell.colour(id)
    var duration := 0.22 * speed
    var aim: Vector2 = target.position if target else cell_point(event.cell) if event.has("cell") else actor.position
    var delta := aim - actor.position
    var figure := actor.get_node_or_null("Sprite") as Figure
    var name_text := str(event.get("ability_name", id.replace("_", " "))).to_upper()
    float_text(actor, name_text, tint.lightened(0.35), duration*3.4)
    # Attack powers release with their actual blow, after any approach or reactions.
    if not str(event.get("attack", "")).is_empty(): return
    var start := _release(actor, figure, delta)
    var pose := figure and figure.motion and figure.motion.ability_poses.has(id)
    var windup := duration*0.8
    if figure and figure.motion and not pose:
        windup = figure.motion.windup_seconds(speed, figure.tuning)
    var charge := Spell.play(self, id, "charge", start, windup)
    if figure and figure.motion and not pose:
        await figure.strike(delta, true, speed)
    else:
        if figure:
            figure.show_ability(id)
            figure.face(delta)
        await charge.finished
    if event.has("impact"):
        await _animate_blast(start, event, duration)
    elif delta.length_squared() < 1:
        await Spell.play(self,id,"impact",actor.position,duration*1.65).finished
    else:
        var end := aim + (Vector2(0,-23) if target else Vector2.ZERO)
        await Spell.play(self,id,"flight",start,duration*1.35,end-start).finished
        if not event.get("success", true):
            await float_at(aim,"RESISTED" if id=="binding_thread" else "FAILED",tint,duration*1.6)
        elif target:
            if id == "binding_thread":
                float_text(target, "BOUND" if event.get("slows",false) else "WEAKENED", tint, duration*2)
            if id not in ["grasping_roots","grave_bind","pinning_stakes"]:
                Spell.play(self,id,"impact",aim,duration*1.8)
        else:
            FX.play(self,"sparks",end,Vector2.ZERO,tint,duration)
    if figure: figure.rest()

func _animate_blast(start: Vector2, event: Dictionary, duration: float) -> void:
    var id := str(event.ability)
    var tint := Spell.colour(id)
    var end := cell_point(event.impact)
    var aim := cell_point(event.cell)
    var reticle := Line2D.new()
    reticle.points = hex_points(aim)
    reticle.closed = true
    reticle.width = 3
    reticle.default_color = Color("fff3bc")
    reticle.z_index = 16
    add_child(reticle)
    await Spell.play(self,id,"lob",start,duration*2,aim-start,end-aim).finished
    reticle.queue_free()
    if not event.success:
        await float_at(aim, "LOST", tint, duration*2)
        return
    if aim != end: float_at(aim,"SCATTER",Color("fff3bc"),duration*2)
    Spell.play(self,id,"impact",end,duration*2)
    flash_cells([event.impact], Color(tint.lightened(0.55), 0.8), duration*1.6)
    await get_tree().create_timer(duration*0.35).timeout
    for cell in event.cells:
        if cell_point(cell) != end:
            Spell.play(self,id,"splash",cell_point(cell),duration*1.5,end-cell_point(cell))
    await flash_cells(event.cells, Color(tint,0.42), duration*1.3)

func _wrap_linen(at: Vector2, duration: float) -> void:
    var wraps := Node2D.new()
    wraps.position = at
    wraps.z_index = 18
    add_child(wraps)
    var tighten := create_tween().set_parallel()
    for i in 3:
        var band := Line2D.new()
        band.width = 5
        band.default_color = Color("ffe6aa")
        for step in 19:
            var angle := PI * step / 18.0
            band.add_point(Vector2(24 * cos(angle), 6 * sin(angle) - i * 10))
        band.rotation = 0.23 if i == 1 else -0.18
        wraps.add_child(band)
        tighten.tween_property(band, "scale", Vector2.ONE, duration).from(Vector2(1.7, 1)).set_delay(i * duration * 0.25)
    tighten.chain().tween_property(wraps, "modulate:a", 0.0, duration)
    await tighten.finished
    wraps.queue_free()

func _strike(actor: Node2D, aim: Vector2, shot: bool, speed: float, combo: bool, power := "") -> void:
    var duration := 0.22 * speed
    var start := actor.position
    var delta := aim - start
    var hit := aim + Vector2(0, -22)
    var colour := Color("ffac36") if combo else Color("ffdf9a")
    var figure := actor.get_node_or_null("Sprite") as Figure
    var animated := figure != null and figure.motion != null
    if shot and not power.is_empty():
        var origin := _release(actor, figure, delta)
        var windup := figure.motion.windup_seconds(speed,figure.tuning) if animated else duration
        var charge := Spell.play(self,power,"charge",origin,windup)
        if animated: await figure.strike(delta,true,speed)
        else: await charge.finished
        await Spell.play(self,power,"flight",origin,duration*1.45,hit-origin).finished
        Spell.play(self,power,"impact",aim,duration*1.9)
        return
    if animated: await figure.strike(delta, shot, speed)
    if shot:
        var id := str(actor.get_meta("art_id", ""))
        var kind := "arrow"
        var release := Vector2(0, -22)
        if animated:
            kind = figure.motion.projectile
            release = figure.motion.release
            if figure.flip_h: release.x *= -1
        elif "slinger" in id: kind = "stone"
        elif id in ["storm_caller", "pharaoh_lich", "djinn", "wind_djinn", "vein_spitter", "vein_caller", "reed_weaver", "ushari", "sand_wraith"]:
            kind = "orb"
        if kind == "orb":
            colour = Color("b9ff45") if id in ["vein_spitter", "reed_weaver", "ushari"] else Color("b36aff")
        await FX.play(self, kind, start + release, hit - start - release, colour, duration * 1.35).finished
        FX.play(self, "sparks", hit, delta, colour, duration * 1.3)
        return
    if not animated:
        var lunge := create_tween()
        lunge.tween_property(actor, "position", start - delta.normalized()*5, duration * 0.24)
        lunge.tween_property(actor, "position", start + delta*0.36, duration * 0.36).set_trans(Tween.TRANS_QUAD).set_ease(Tween.EASE_IN)
        await lunge.finished
    if not animated or figure.motion.slash:
        FX.play(self, "slash", hit, delta, colour, duration * 0.83)
    FX.play(self, "sparks", hit, delta, colour, duration * 1.25)
    if not animated:
        var recover := create_tween()
        recover.tween_property(actor, "position", start, duration * 0.53).set_trans(Tween.TRANS_SINE)
        await recover.finished

func animate(event: Dictionary, speed: float) -> void:
    var actor: Node2D = actors.get(event.unit)
    var target: Node2D = actors.get(event.target)
    var duration := 0.22 * speed
    match event.type:
        "move":
            if actor:
                if event.get("free_step", false): float_text(actor, "FREE STEP", Color("80c8c0"), duration * 3)
                var figure := actor.get_node_or_null("Sprite") as Figure
                if figure: figure.rest()
                var animated := figure != null and figure.motion != null
                var seconds := figure.motion.travel_seconds(speed, figure.tuning) if animated else 0.12 * speed
                var cycles := figure.motion.stride_cycles_per_hex(figure.tuning) if animated else 0.0
                var phase := 0.0
                for cell in event.path:
                    var step := cell_point(cell) - actor.position
                    var tween := create_tween().set_parallel()
                    if animated:
                        figure.face(step)
                        tween.tween_method(figure.stride, phase, phase + cycles, seconds)
                        phase += cycles
                    elif figure:
                        var foot := figure.position.y
                        tween.tween_property(figure, "position:y", foot - 4.0, seconds * 0.5).set_trans(Tween.TRANS_SINE)
                        tween.tween_property(figure, "position:y", foot, seconds * 0.5).set_delay(seconds * 0.5).set_trans(Tween.TRANS_SINE)
                    FX.play(self, "dust", actor.position, step, Color("ffe3a3"), duration * 1.7)
                    tween.tween_property(actor, "position", cell_point(cell), seconds)
                    await tween.finished
                if figure: figure.rest()
        "poison":
            if actor:
                _pulse(actor.position, ZONE_ICON_COLORS.venom_gas, 36, duration * 1.5)
                await float_text(actor, "POISON", ZONE_ICON_COLORS.venom_gas, duration * 1.5)
        "xp":
            if actor: await float_text(actor, "+%d XP" % int(event.xp), Color("9cdcff"), duration * 1.5)
        "level", "choice":
            if actor:
                var words := "CHOOSE A PATH" if event.type == "choice" else "LEVEL %d" % int(event.level)
                _pulse(actor.position, Color("ffdf80"), 52, duration * 2)
                await float_text(actor, words, Color("ffdf80"), duration * 2)
        "attack":
            if actor and target:
                if event.get("double_strike", false): float_text(actor, "WAR NOTE", Color("ffdf80"), duration * 3)
                elif event.get("retaliation", false): float_text(actor, "COUNTER", Color("ffbc91"), duration * 2)
                if int(event.get("combo_pct", 0)) > 0:
                    float_at(actor.position + Vector2(0, -24), "COMBO +%d%%" % int(event.combo_pct), Color("ffdf80"), duration * 3)
                if event.flanked: float_text(target, "PINNED", Color("f7d580"), duration * 2)
                if event.get("blocked", false): float_text(target, "BLOCKED SHOT ½", Color("ffb08a"), duration * 3)
                if event.get("reaction", false): float_text(actor, "REACTION SHOT", Color("ff9d7a"), duration * 3)
                if event.get("opportunity", false): float_text(actor, "OPPORTUNITY STRIKE", Color("ff9d7a"), duration * 3)
                if event.get("punish", false): float_text(actor, "MARK STRIKE", Color("f8c840"), duration * 3)
                await _strike(actor, target.position, event.get("ranged", false), speed, int(event.get("combo_pct", 0)) > 0, str(event.get("ability","")))
        "damage":
            # Damage events identify the damaged stack as `unit`, not `target`.
            if actor:
                var hp := maxi(0, int(actor.get_meta("hp")) - int(event.damage))
                actor.set_meta("hp", hp)
                var unit_hp := int(actor.get_meta("unit_hp"))
                actor.get_node("Count").text = _badge(actor.get_meta("companion", false), hp, unit_hp, ceili(float(hp) / float(unit_hp)))
                var kills := int(event.get("kills", 0))
                var guarding := "\nshields" if event.get("bodyguard", false) else ""
                # A special character is one figure: it falls, it is not "1 slain".
                var lost := ("\n%d slain" % kills) if kills > 0 else ""
                if actor.get_meta("companion", false): lost = "\nfalls" if int(event.get("remaining", 1)) == 0 else ""
                float_text(actor, "−%d%s%s" % [event.damage, lost, guarding], Color("ffbc91"), duration * 3)
                var figure := actor.get_node_or_null("Sprite") as Figure
                var tween := create_tween().set_parallel()
                if figure and figure.motion:
                    figure.rest()
                    tween.tween_method(figure.recoil, 0.0, 1.0, figure.motion.hit_duration(speed, figure.tuning))
                actor.modulate = Color(2.0, 0.45, 0.3)
                tween.tween_property(actor, "modulate", Color.WHITE, duration)
                await tween.finished
                if figure: figure.rest()
        "death":
            if actor:
                var tween := create_tween()
                tween.tween_property(actor, "modulate:a", 0.0, duration)
                await tween.finished
                actor.hide()
        "obstacle_attack":
            # A stack hacks at (or shoots) an obstacle on event.cell.
            if actor and event.has("cell"):
                var aim := cell_point(event.cell)
                await _strike(actor, aim, event.get("ranged", false), speed, false)
        "obstacle_damage":
            if event.has("cell"):
                var left := int(event.get("remaining", 0))
                _obstacle_hp[Vector2i(int(event.cell[0]), int(event.cell[1]))] = left
                queue_redraw()
                await float_at(cell_point(event.cell), "−%d%s" % [int(event.damage), "\nfelled" if left <= 0 else ""], Color("ffd9a0"), duration * 3)
        "defend":
            if actor:
                var chips: Array = [{"code": "D+", "sign": 1}]
                for code in actor.get_node("Effects").get_meta("codes", []):
                    if code != "D+": chips.append({"code": code, "sign": 1 if str(code).ends_with("+") else (-1 if str(code).ends_with("−") else 0)})
                _set_chips(actor, chips)
                _pulse(actor.position, Color("b9e0cc"), 42, duration * 1.5)
                await float_text(actor, "DEFEND", Color("b9e0cc"), duration)
        "ability", "curse":
            if actor: await _cast(actor, target, event, speed)
        "status":
            var condition := str(event.get("condition", ""))
            if actor and event.get("ability") == "grave_bind": _wrap_linen(actor.position, duration)
            if actor and event.get("ability") in ["grasping_roots","pinning_stakes"]:
                Spell.play(self,event.ability,"impact",actor.position,duration*2)
            if actor and condition == "marked":
                # `target` is the marker: both wear the sign at once.
                var colour := mark_color(str(event.get("target", "")))
                _set_mark(actor, "marked", colour)
                if target and mark_badge(str(event.target)) != "marked": _set_mark(target, "marker", colour)
                await float_text(actor, "MARKED", Color("f8c840"), duration * 2)
            elif actor and not condition.is_empty():
                var names: Array = []
                for tag in actor.get_node("Conditions").get_meta("tags", []):
                    for name in CONDITIONS:
                        if CONDITIONS[name].tag == tag: names.append(name)
                var words: Array[String] = []
                for name in condition.split(","):
                    if not name in names: names.append(name)
                    words.append(str(CONDITIONS.get(name, {"tag": name.to_upper()}).tag))
                _set_conditions(actor, names)
                await float_text(actor, " ".join(words), CONDITIONS.get(condition.split(",")[0], {"bg": Color("d9b4ed")}).bg.lightened(0.3), duration * 2)
            elif actor:
                # Until the next sync says what it changes: a chip with the effect's initials.
                var title := str(event.get("ability_name", "?"))
                var chips: Array = []
                for code in actor.get_node("Effects").get_meta("codes", []): chips.append({"code": code, "sign": 1 if str(code).ends_with("+") else (-1 if str(code).ends_with("−") else 0)})
                chips.append({"code": title.substr(0, 1).to_upper() + title.substr(1, 1).to_lower(), "sign": 0})
                _set_chips(actor, chips)
                await float_text(actor, title, Color("d9b4ed"), duration * 2)
        "shove":
            # Thrown back or dragged closer: the stack slides along the engine's path.
            if actor:
                var how := str(event.get("how", "pull" if event.get("pull", false) else "push"))
                var word: String = {"push": "PUSHED", "pull": "PULLED", "slide": "THROWN", "swap": "SWAP", "step_in": "STEPS IN"}.get(how, "MOVED")
                float_text(actor, word, Color("d9b4ed"), duration * 3)
                for cell in event.get("path", []):
                    var slide := create_tween()
                    slide.tween_property(actor, "position", cell_point(cell), 0.1 * speed)
                    await slide.finished
                if event.get("stopped_short", false): float_text(actor, "STOPPED", Color("ffb08a"), duration * 3)
        "obstacle_placed":
            if event.has("cell"):
                Spell.play(self,str(event.get("ability","")),"impact",cell_point(event.cell),duration*1.8)
                _raised.append({"cell": event.cell, "kind": str(event.get("kind", "tree")), "fieldwork": false})
                queue_redraw()
                await float_at(cell_point(event.cell), str(event.get("kind", "")).capitalize(), Color("ffd9a0"), duration * 2)
        "obstacle_cleared":
            if event.has("cell"):
                _removed[Vector2i(int(event.cell[0]), int(event.cell[1]))] = true
                queue_redraw()
                await float_at(cell_point(event.cell), "cleared", Color("ffd9a0"), duration * 2)
        "zone_placed":
            var cells: Array = event.get("cells", [])
            if not cells.is_empty():
                var owner: Dictionary = {}
                for unit in state.get("units", []):
                    if unit.key == event.unit: owner = unit
                _placed_zones.append({"id": int(event.get("zone", -1)), "kind": str(event.get("kind", "")), "cells": cells,
                    "side": str(owner.get("side", "player" if owner.get("player", true) else "enemy")),
                    "rounds_left": int(event.get("turns", 0)), "damage": int(event.get("damage", 0))})
                queue_redraw()
                if _overlay: _overlay.queue_redraw()
                var spell := str(event.get("ability",""))
                var wash: Color = Spell.colour(spell) if spell else ZONE_ICON_COLORS[zone_icon(str(event.get("kind","")))]
                for cell in cells:
                    Spell.play(self,spell,"zone",cell_point(cell),duration*2)
                await flash_cells(cells, Color(wash, 0.55), duration * 2)
        "zone":
            # A stack sets a zone off: the hex flares, the zone's name rises; the damage event that follows shows the number.
            if event.has("cell"):
                var icon := zone_icon(str(event.get("kind", "")))
                var flare: Color = Spell.colour(event.ability) if event.has("ability") else ZONE_ICON_COLORS[icon]
                FX.play(self,"sparks",cell_point(event.cell),Vector2.ZERO,flare,duration*1.45)
                float_at(cell_point(event.cell) + Vector2(0, -22), str(event.get("ability_name", event.get("kind", ""))).to_upper() + "!", flare.lightened(0.35), duration * 3)
                _pulse(cell_point(event.cell), flare, 42, duration * 1.5)
                await flash_cells([event.cell], Color(flare, 0.7), duration * 1.5)
        "zone_expired":
            var cells: Array = event.get("cells", [])
            _gone_zones[int(event.get("zone", -1))] = true
            queue_redraw()
            if _overlay: _overlay.queue_redraw()
            if not cells.is_empty():
                float_at(cell_point(cells[0]), "%s fades" % str(event.get("ability_name", event.get("kind", ""))), Color("c8b888"), duration * 2)
                await flash_cells(cells, Color(Color("685040"), 0.5), duration)
        "bitten":
            # `unit` is the stack that was bitten, `target` the biter.
            if actor:
                actor.get_node("Bitten").visible = true
                await float_text(actor, "BITTEN", MAD_COLOR, duration * 3)
        "madness":
            if actor:
                actor.get_node("Mad").visible = true
                actor.modulate = Color(1.8, 0.6, 1.6)
                var tween := create_tween()
                tween.tween_property(actor, "modulate", Color.WHITE, duration * 2)
                float_text(actor, "GONE MAD!", MAD_COLOR, duration * 4)
                await tween.finished
        _:
            await get_tree().process_frame
