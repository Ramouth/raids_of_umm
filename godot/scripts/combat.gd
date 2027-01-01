extends Control

signal finished(result: Dictionary)
signal playtest_events(events: Array, turn: int, used_auto: bool)
signal playtest_ended(result: Dictionary)
const Board = preload("res://scripts/combat_board.gd")
const TEXT := Color("e8d8b3")
const DIM := Color("a8977a")
const FRIEND := Color("9fd4b4")
const FOE := Color("ff9f86")
const GOLD := Color("f7d580")
const MAD := Board.MAD_COLOR
## What a bite means, said wherever a bitten stack is described.
const BITE_RULE := "each of its turns it may go mad (15%) and attack the nearest stack, friend or foe"
const CURE_RULE := "End the day in a town you hold to cure it"
var bridge: RefCounted
var state: Dictionary = {}
var units: Dictionary = {}   # key -> unit dictionary of the current state
var busy := true
var animation_speed := 1.0
var auto_battle := false
var _returned := false
var _ai_scheduled := false
var board: Control
var heading: Label
var turn_label: Label
var order_caption: Label
var initiative: HBoxContainer
var status: RichTextLabel
## Red line at the top of the board: which companions the enemy can reach.
var warning: RichTextLabel
var _warning_back: ColorRect
## The status line's height: one line at its usual size, two when the text is long.
const STATUS_ROOM := 38.0
## The warning's height: one line, or two small ones over the top of the field.
const WARNING_LINE := 24.0
const WARNING_ROOM := 40.0
var inspection: RichTextLabel
var log_view: RichTextLabel
var defend: Button
const DEFEND_TEXT := "Defend · D   (+25% defence until its next turn)"
## One button per active ability of the stack whose turn it is (state.active_abilities).
var _arena := false
var _arena_margin := 0.0
var _footer_frame: Panel
var _header_frame: Panel
var _board_frame: Panel
var _status_frame: Panel
var _side_frame: Panel
var _basic: Button
var _action_note: Label
var _log_toggle: Button
var _ability_box: HBoxContainer
## The ability being aimed ("" when none): its legal hexes are lit and a click on one uses it.
var _ability_id := ""
## Pointer over an ability button: the status line explains it (and why it cannot be used).
var _ability_hover := ""
## What each side is called in the turn line, the inspector and the result.
## A skirmish names them ("Player 1", "Player 2", "The AI").
var side_names := {"player": "Your army", "enemy": "The enemy"}
## The button that closes the battle once it is over.
var return_text := "Return to the desert"
## Hotseat: covers the field while the screen passes between the two players' deployments.
var handover: Control
var _handover_label: Label
var _handover_shown_for := ""
## Hotseat: an auto-battle tick made mid-animation, applied when it ends (-1 none, 0 off, 1 on).
var _auto_wish := -1
var retreat: Button
## The key to the board's colours and marks, under the buttons: only the lines
## that apply to what is on the board now.
var legend: RichTextLabel
## After the battle the turn-order band says what each side lost.
var _band_note: Label
var _handover_shade: ColorRect
## A skirmish swaps the deployment help in the log for the battle help when the fight starts.
var _battle_help_due := false
var auto_button: CheckButton
var return_button: Button
var confirm_retreat: ConfirmationDialog
## Plain-text combat log (newest last); the RichTextLabel shows it coloured.
var history: Array[String] = []
var _pinned_key := ""
var _hover_key := ""
var _hover_cell: Array = []
var _last_round := 1
var _pointer := Vector2.ZERO
## Move-and-attack option picked for the hovered target (standing hex, path, forecast).
var _stand: Dictionary = {}
## Ctrl/Shift+click waypoints: the active stack walks through them in order.
var waypoints: Array = []
## Pointer over the Defend button: the status line explains the stance.
var _defend_hover := false
var begin_button: Button
var skip_orders_button: Button
var _orders_scroll: ScrollContainer
var _marshal_panel: Control
var _marshal_selection: Label
var _marshal_help: Label
var _orders_list: VBoxContainer
var _fieldwork_box: VBoxContainer
var _fieldwork_kind := "barricade"
var _orders: Array = []   # Tactics: keys of your stacks that act first, in order
## Deployment: the stack picked up to be placed ("" when none).
var _place_key := ""
## The stack taken by madness this turn: its blows are logged as madness, not orders.
var _mad_key := ""
## Companion tips: the engine decides (CombatSession, from the encounter's
## "tips" = the adventure's tip_context) and puts the one now due in the reply's
## state.tip ({id, speaker, text}); this screen only shows it.
## The speech panel over the log: a companion's portrait and one line.
var tip_panel: Panel
var tip_portrait: TextureRect
var tip_speaker: Label
var tip_text: Label
## The tip shown in this battle, by id ("" when none yet).
var tip_shown := ""
var _tip_serial := 0           # stale auto-hide timers check this
## Banter: the reply's state.exchanges ({id, lines: [{speaker, text}], after_event})
## play line by line as speech bubbles over the speaker's stack, after the
## animation of event `after_event`; the tip panel and the log carry them too.
## The bubble now on screen (null when none) and every line spoken this battle,
## in order ({id, speaker, text, on_board}).
var speech_bubble: Control
var spoken: Array = []
## Reckless stacks (units "reckless": Aldren) take their own turns inside the
## reply of the action before (events "auto": true); the screen plays them as
## his charge and refuses orders for him.
const RECKLESS_RULE := "Charges on his own: on his turns he picks his own fight and takes no orders. You still place him before the battle."
const CHARGE := Color("ffb347")
## Where the rules data lives (a smoke test points this at a fixture copy).
var data_dir := "res://content/data"
## The state a reply brings, while its events play (the one on screen is still the old one).
var _incoming: Dictionary = {}
## Aiming an ability takes up to two clicks: the target, then (an attack with several
## standing hexes, or a slide) where to strike from or where to put it.
var _ability_target: Array = []
var _ability_step := ""   # "" picking the target · "from" the standing hex · "to" the slide's destination
## Free steps: the stack chosen to step now (a unit key).
var _step_key := ""
var steps_done: Button

func _ready() -> void:
    mouse_filter = Control.MOUSE_FILTER_STOP
    size = Vector2(1280, 800)
    var background := ColorRect.new()
    background.color = Color("191610")
    background.size = size
    background.mouse_filter = Control.MOUSE_FILTER_IGNORE
    add_child(background)
    _header_frame = _panel(Rect2(24, 10, 1232, 142))
    _board_frame = _panel(Rect2(24, 160, 750, 456))
    _status_frame = _panel(Rect2(24, 622, 750, 40))
    _side_frame = _panel(Rect2(808, 160, 448, 502))
    _footer_frame = _panel(Rect2(24, 670, 1232, 120))
    heading = _label(Vector2(40, 16), Vector2(560, 34), 24)
    heading.text = "THE SEALED TOMB"
    turn_label = _label(Vector2(600, 18), Vector2(640, 30), 18)
    turn_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
    order_caption = _label(Vector2(40, 54), Vector2(1200, 20), 12)
    order_caption.text = "TURN ORDER · Speed + d6, highest total first · Ties between the armies go by coin and change hands each round · Same-side ties keep army order"
    order_caption.add_theme_color_override("font_color", DIM)
    _band_note = _label(Vector2(40, 82), Vector2(1200, 60), 17)
    _band_note.name = "BandNote"
    _band_note.hide()
    initiative = HBoxContainer.new()
    initiative.position = Vector2(40, 74)
    initiative.size = Vector2(1200, 74)
    initiative.add_theme_constant_override("separation", 6)
    add_child(initiative)
    board = Board.new()
    board.position = Vector2(28, 162)
    board.size = Vector2(750, 450)
    add_child(board)
    board.cell_clicked.connect(_cell_clicked)
    board.cell_right_clicked.connect(_cell_right_clicked)
    board.cell_hovered.connect(_cell_hovered)
    board.pointer_moved.connect(_pointer_moved)
    status = _rich(Vector2(36, 623), Vector2(730, STATUS_ROOM), 15)
    status.name = "Status"
    status.scroll_active = false
    # Behind a warning of two lines, so it reads over the top row of the field.
    _warning_back = ColorRect.new()
    _warning_back.color = Color(0.098, 0.086, 0.063, 0.88)
    _warning_back.position = Vector2(28, 162)
    _warning_back.mouse_filter = Control.MOUSE_FILTER_IGNORE
    _warning_back.hide()
    add_child(_warning_back)
    warning = _rich(Vector2(36, 164), Vector2(730, 24), 14)
    warning.name = "Warning"
    warning.scroll_active = false
    inspection = _rich(Vector2(826, 168), Vector2(418, 284), 16)
    inspection.scroll_active = false
    _ability_box = HBoxContainer.new()
    _ability_box.name = "Abilities"
    _ability_box.position = Vector2(830, 458)   # one row with Defend, which narrows to make room
    _ability_box.size = Vector2(266, 46)
    _ability_box.add_theme_constant_override("separation", 6)
    add_child(_ability_box)
    _ability_box.hide()
    defend = _button(DEFEND_TEXT, Vector2(830, 458), _defend)
    defend.mouse_entered.connect(func():
        _defend_hover = true
        _update_status())
    defend.mouse_exited.connect(func():
        _defend_hover = false
        _update_status())
    _fieldwork_box = VBoxContainer.new()
    _fieldwork_box.position = Vector2(830, 341)
    _fieldwork_box.size = Vector2(400, 84)
    _fieldwork_box.add_theme_constant_override("separation", 8)
    add_child(_fieldwork_box)
    for kind in ["barricade", "stakes"]:
        var button := Button.new()
        button.name = kind
        button.custom_minimum_size.y = 36
        button.pressed.connect(func():
            _fieldwork_kind = kind
            _refresh())
        _fieldwork_box.add_child(button)
    _fieldwork_box.hide()
    _orders_scroll = ScrollContainer.new()
    _orders_scroll.position = Vector2(830, 286)
    _orders_scroll.size = Vector2(400, 100)
    _orders_scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
    add_child(_orders_scroll)
    _orders_list = VBoxContainer.new()
    _orders_list.size_flags_horizontal = Control.SIZE_EXPAND_FILL
    _orders_list.add_theme_constant_override("separation", 4)
    _orders_scroll.add_child(_orders_list)
    _orders_scroll.hide()
    skip_orders_button = _button("Skip skill · Use the dice order", Vector2(830, 392), _skip_orders)
    skip_orders_button.size.y = 36
    skip_orders_button.hide()
    begin_button = _button("Begin the battle · Enter", Vector2(830, 458), give_orders)
    begin_button.hide()
    steps_done = _button("Done stepping · Enter", Vector2(830, 458), end_free_steps)
    steps_done.name = "StepsDone"
    steps_done.tooltip_text = "Give up the free steps not yet taken; the battle goes on."
    steps_done.hide()
    retreat = _button("Retreat…", Vector2(830, 510), func(): confirm_retreat.popup_centered())
    retreat.size = Vector2(190, 36)
    auto_button = CheckButton.new()
    auto_button.text = "Auto-battle"
    auto_button.position = Vector2(1030, 510)
    auto_button.size = Vector2(200, 36)
    auto_button.clip_text = true
    auto_button.add_theme_font_size_override("font_size", 14)
    auto_button.add_theme_color_override("font_color", TEXT)
    auto_button.toggled.connect(_auto_toggled)
    add_child(auto_button)
    legend = _rich(Vector2(826, 550), Vector2(420, 110), 12)
    legend.name = "Legend"
    legend.scroll_active = false
    return_button = _button(return_text, Vector2(830, 458), _return)
    return_button.hide()
    log_view = _rich(Vector2(40, 676), Vector2(1200, 108), 15)
    log_view.scroll_following = true
    confirm_retreat = ConfirmationDialog.new()
    confirm_retreat.title = "Retreat from battle?"
    confirm_retreat.dialog_text = "Keep your surviving units, but leave the enemy holding the field.\nYou receive no loot. Casualties are permanent for this expedition."
    confirm_retreat.confirmed.connect(func(): issue("retreat"))
    confirm_retreat.canceled.connect(_schedule_ai)
    add_child(confirm_retreat)
    _marshal_panel = Control.new()
    _marshal_panel.name = "MarshalOpening"
    _marshal_panel.size = size
    _marshal_panel.mouse_filter = Control.MOUSE_FILTER_STOP
    add_child(_marshal_panel)
    var shade := ColorRect.new()
    shade.size = size
    shade.color = Color(0.04, 0.04, 0.03, 0.96)
    _marshal_panel.add_child(shade)
    var title := _label(Vector2(240, 72), Vector2(800, 54), 32)
    title.text = "MARSHAL · CHOOSE YOUR STARTER"
    title.reparent(_marshal_panel)
    _marshal_help = _label(Vector2(240, 140), Vector2(800, 90), 20)
    _marshal_help.reparent(_marshal_panel)
    _orders_scroll.reparent(_marshal_panel)
    _orders_scroll.position = Vector2(240, 248)
    _orders_scroll.size = Vector2(800, 340)
    _marshal_selection = _label(Vector2(240, 604), Vector2(800, 62), 18)
    _marshal_selection.reparent(_marshal_panel)
    skip_orders_button.reparent(_marshal_panel)
    skip_orders_button.position = Vector2(240, 684)
    skip_orders_button.size = Vector2(380, 48)
    _marshal_panel.hide()
    _build_tip_panel()
    _build_handover()
    get_viewport().size_changed.connect(_resize)
    _resize()

## Sizes the board to the layout (11 x 5 field, 13 x 9 ambush lane, ...) and
## scales it down to fit the board panel, centred.
func _fit_board() -> void:
    var natural: Vector2 = board.natural_size()
    var room := Vector2(774 + 2 * _arena_margin, 522) if _arena else Vector2(750, 450)
    # Centre on the hexes themselves. Odd columns extend half a hex lower.
    var origin := Vector2.ZERO
    var extent := natural
    if _arena:
        var edge := Vector2(51, 61)
        origin = Board.ORIGIN - edge
        extent = Vector2((board.grid_width() - 1) * 60, (board.grid_height() - 0.5) * Board.HEX.y) + edge * 2.0
    var fit := minf(1.22 if _arena else 1.0, minf(room.x / extent.x, room.y / extent.y))
    board.size = natural.max(origin + extent)
    board.scale = Vector2.ONE * fit
    board.position = (Vector2(28 - _arena_margin, 90) if _arena else Vector2(28, 162)) + (room - extent * fit) / 2.0 - origin * fit
    board.set_mark_scale(clampf(1.0 / fit, 1.0, 1.25))   # chips stay readable on a field scaled down to fit

func _resize() -> void:
    var viewport_size := get_viewport_rect().size
    scale = Vector2.ONE * minf(viewport_size.x / 1280.0, viewport_size.y / 800.0)
    position = (viewport_size - size * scale) / 2.0
    if _arena:
        _expand_arena(viewport_size.x / scale.x)
        _fit_board()
    if _handover_shade != null:   # the cover hides the whole window, not only the 1280 x 800 page
        _handover_shade.position = -position / scale
        _handover_shade.size = viewport_size / scale

func _label(at: Vector2, dimensions: Vector2, font_size: int) -> Label:
    var label := Label.new()
    label.position = at
    label.size = dimensions
    label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
    label.mouse_filter = Control.MOUSE_FILTER_IGNORE
    label.add_theme_font_size_override("font_size", font_size)
    label.add_theme_color_override("font_color", TEXT)
    add_child(label)
    return label

func _rich(at: Vector2, dimensions: Vector2, font_size: int) -> RichTextLabel:
    var label := RichTextLabel.new()
    label.position = at
    label.size = dimensions
    label.bbcode_enabled = true
    label.mouse_filter = Control.MOUSE_FILTER_IGNORE
    for font in ["normal_font_size", "bold_font_size"]:
        label.add_theme_font_size_override(font, font_size)
    label.add_theme_color_override("default_color", TEXT)
    add_child(label)
    return label

func _button(text: String, at: Vector2, action: Callable) -> Button:
    var button := Button.new()
    button.text = text
    button.position = at
    button.size = Vector2(400, 46)
    _style_button(button)
    button.pressed.connect(action)
    add_child(button)
    return button

## `encounter`: a once-per-battle power, framed in gold (2 px) so it reads as the big moment.
## `greyed`: an ability button's own look when it cannot be pressed (spent, not now).
func _style_button(button: Button, encounter := false, greyed := false) -> void:
    var style := StyleBoxFlat.new()
    style.bg_color = Color("392b1c")
    style.border_color = Color("f8c840") if encounter else Color("806037")
    style.set_border_width_all(2 if encounter else 1)
    button.add_theme_stylebox_override("normal", style)
    var hover := style.duplicate() as StyleBoxFlat
    hover.bg_color = Color("51402b")
    button.add_theme_stylebox_override("hover", hover)
    button.add_theme_color_override("font_color", TEXT)
    if not greyed: return
    var shut := style.duplicate() as StyleBoxFlat   # spent or not usable now
    shut.bg_color = Color("241e16")
    shut.border_color = Color("4a3c28")
    shut.set_border_width_all(1)
    button.add_theme_stylebox_override("disabled", shut)
    button.add_theme_color_override("font_disabled_color", Color("6e6250"))

func _panel(rect: Rect2) -> Panel:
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
    return panel

func begin(army: Array, encounter: Dictionary, title: String) -> bool:
    heading.text = title.to_upper()
    if not ClassDB.class_exists("UmmCombat"):
        _log("Native combat is missing. Run scripts/build_godot_combat.sh and restart Godot.")
        return false
    bridge = ClassDB.instantiate("UmmCombat")
    var reply := _decode_reply(bridge.begin_battle(ProjectSettings.globalize_path(data_dir),JSON.stringify(army), JSON.stringify(encounter)))
    if not reply.get("ok", false):
        _log(str(reply.get("error", "Could not start combat.")))
        return false
    _set_state(reply.state)
    board.sync(state)
    _fit_board()
    _log("Each stack rolls d6 once per battle. Speed + roll sets initiative. %s. Same-side ties keep army order. Marshal opening orders apply only in round one." % _ties_text(), GOLD)
    _log("Click an enemy to walk up and strike it in one turn — where your cursor sits around the target picks the side you attack from (strike opposite an ally to PIN: +50%, no retaliation). Clicking a green hex only moves. Archers shoot anyone, with no retaliation, but a stack in the line of fire halves the shot, and an archer with an enemy next to it cannot shoot: it must fight hand to hand, at half damage. Companions (gold ring) hit hard and fall fast: their aura shields nearby troops, and a stack beside them takes half of every melee blow.", DIM)
    _consume(reply)
    return true

## A battle skirmish (UmmCombat.skirmish_start): two bought armies on a symmetric
## field, against the AI or a second player on this screen. `options` is the
## bridge's {layout, seed?, control, swap_sides, budget}; the engine checks both
## armies against the budget and its refusal comes back as last_error.
var last_error := ""
func begin_skirmish(first: Array, second: Array, options: Dictionary, title: String) -> bool:
    heading.text = title.to_upper()
    if not ClassDB.class_exists("UmmCombat"):
        last_error = "Native combat is missing. Run scripts/build_godot_combat.sh and restart Godot."
        _log(last_error)
        return false
    bridge = ClassDB.instantiate("UmmCombat")
    var reply := _decode_reply(bridge.skirmish_start(ProjectSettings.globalize_path(data_dir), JSON.stringify(first), JSON.stringify(second), JSON.stringify(options)))
    if not reply.get("ok", false):
        last_error = str(reply.get("error", "Could not start the skirmish."))
        _log(last_error, FOE)
        return false
    _setup_arena()
    _set_state(reply.state)
    board.sync(state)
    _fit_board()
    retreat.text = "Concede the battle…"
    confirm_retreat.title = "Concede the battle?"
    confirm_retreat.dialog_text = "The side whose turn it is gives up the field, and the other side wins."
    _log("Before the battle, click a stack and then a hex inside the gold border to reposition it. Press Enter when ready.", GOLD)
    _battle_help_due = true
    _consume(reply)
    return true

# Skirmish layout. Campaign battles retain their Marshal initiative controls.
func _setup_arena() -> void:
    if _arena: return
    _arena = true
    # Keep the board large and show the next stacks below the acting side.
    turn_label.position.y = 11
    turn_label.size.y = 24
    order_caption.position = Vector2(510, 36)
    order_caption.size = Vector2(730, 20)
    order_caption.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
    order_caption.add_theme_font_size_override("font_size", 14)
    order_caption.autowrap_mode = TextServer.AUTOWRAP_OFF
    order_caption.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
    heading.size.x = 462
    heading.autowrap_mode = TextServer.AUTOWRAP_OFF
    heading.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
    initiative.hide()
    _header_frame.size.y = 48
    _board_frame.position.y = 66
    _board_frame.size = Vector2(782, 550)
    _status_frame.size.x = 782
    _side_frame.position = Vector2(814, 66)
    _side_frame.size = Vector2(442, 596)
    status.size.x = 758
    warning.position.y = 68
    _warning_back.position.y = 66
    inspection.position = Vector2(832, 84)
    inspection.size.x = 406
    legend.position = Vector2(832, 422)
    legend.size = Vector2(406, 126)
    retreat.position = Vector2(832, 608)
    auto_button.position = Vector2(1038, 608)
    _log_toggle = _button("Battle log", Vector2(832, 556), _toggle_log)
    _log_toggle.size = Vector2(406, 40)
    log_view.position = inspection.position
    log_view.size = Vector2(406, 458)
    log_view.hide()
    _band_note.position = Vector2(44, 688)
    _band_note.size = Vector2(758, 90)
    _band_note.add_theme_font_size_override("font_size", 15)
    return_button.position = Vector2(830, 707)
    steps_done.position = Vector2(830, 707)
    _ability_box.position = Vector2(208, 684)
    _ability_box.size = Vector2(868, 92)
    _ability_box.add_theme_constant_override("separation", 8)
    _basic = _button("Move / Attack", Vector2(40, 684), _basic_mode)
    _basic.size = Vector2(160, 92)
    _basic.tooltip_text = "Click a green hex to move or an enemy to attack. This is the default action."
    _action_note = _label(Vector2(230, 698), Vector2(815, 64), 18)
    _action_note.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
    _expand_arena(get_viewport_rect().size.x / scale.x)

# Use the spare horizontal space around the 1280 × 800 canvas on wider displays.
func _expand_arena(width: float) -> void:
    var margin := clampf((width - 1280.0) / 2.0, 0.0, 110.0)
    var delta := margin - _arena_margin
    _arena_margin = margin
    for frame in [_header_frame, _footer_frame, _board_frame, _status_frame]:
        frame.position.x -= delta
        frame.size.x += 2.0 * delta
    for item in [_side_frame, inspection, legend, retreat, auto_button, log_view, _log_toggle, turn_label, order_caption]:
        item.position.x += delta
    for item in [heading, status, warning, _warning_back]:
        item.position.x -= delta
    status.size.x = 758 + 2 * margin
    warning.size.x = status.size.x

func _toggle_log() -> void:
    log_view.visible = not log_view.visible
    inspection.visible = not log_view.visible
    _log_toggle.text = "Back to unit details" if log_view.visible else "Battle log"
    _update_legend()

func _basic_mode() -> void:
    _ability_step = ""
    cancel_aim()

func _refresh_actions(ongoing: bool) -> void:
    var playing := ongoing and not _deploying() and not _stepping()
    var aiming := not _ability_id.is_empty()
    defend.position = Vector2(1084, 684)
    defend.size = Vector2(148, 92)
    defend.text = "Defend   D\n+25% defence"
    defend.add_theme_font_size_override("font_size", 15)
    _basic.visible = playing
    _basic.disabled = not playing or busy or auto_battle or not _human_turn() or _reckless_turn()
    _basic.text = "Cancel power\nMove / Attack" if aiming else "Move / Attack\nClick the field"
    _basic.add_theme_font_size_override("font_size", 15)
    _basic.add_theme_color_override("font_color", TEXT if aiming else FRIEND)
    _action_note.visible = ongoing and not _ability_box.visible
    _action_note.position.x = 230 if playing else 46
    _action_note.size.x = 815 if playing else 756
    if _deploying():
        _action_note.text = "Ready to fight? Keep this formation or reposition your units."
        if not (_hotseat() and _side() == "player"): begin_button.text = "Start battle   ·   Enter"
    elif _stepping():
        _action_note.text = "Choose a ringed ally, then click a highlighted hex to step."
    elif _basic.disabled:
        _action_note.text = "%s  ·  %s is acting" % [_side_name(state.active_side), _unit_name(state.active)]
    else:
        _action_note.text = "Choose a green hex to move or a red target to attack."
    if log_view.visible and (aiming or not ongoing): _toggle_log()

# Short tactical prompts. Rules, numbers and legal targets come from the engine.
const ACTION_EFFECTS := {
    "poisoned_shot": "Shoot + poison", "grave_bind": "Root enemy", "venom_gas": "Weaken area",
    "sandburst": "Blast area", "spore_burst": "Blast area", "skybreak": "Blast area",
    "word_of_ruin": "Blast area", "black_sun": "Blast + cloud",
    "quick_march": "Haste allies", "tailwind": "Haste allies", "scree_fall": "Stop a charge",
    "barb_snare": "Set a trap", "deep_mire": "Slow an area", "shatterstone": "Scatter shot",
    "reed_screen": "Block shots", "cut_channel": "Clear a path", "desert_wind": "Move enemy",
    "crushing_blow": "Smash + push", "repel": "Push away", "blight": "Poison ground", "binding_thread": "Curse enemy",
    "challenge": "Strike + mark", "bramble_ring": "Slow enemies", "shield_leap": "Swap + mark",
    "beacon_fire": "Burn ground", "rally_blast": "Move allies", "thorn_lash": "Shoot + slow",
    "call_grove": "Grow cover", "grasping_roots": "Root enemy", "hook": "Shoot + pull",
    "drag_out": "Pull + daze", "hurl": "Throw enemy", "shield_bash": "Strike + push",
    "caltrops": "Set a trap", "hold_the_line": "Guard allies", "signal_note": "Strike + rally",
    "fire_pots": "Burn ground", "paean": "Boost damage", "sling_stone": "Shoot + weaken",
    "raise_palisade": "Build a wall", "pinning_stakes": "Root enemy", "othismos": "Push + advance",
    "long_spear": "Push + daze", "close_ranks": "Move ally", "crushing_step": "Push + advance",
    "drag_out_ally": "Pull ally", "hook_ally": "Pull ally", "barbed_tongue_ally": "Pull ally",
    "hurl_basic": "Slide enemy", "close_ranks_basic": "Slide ally", "desert_wind_basic": "Slide enemy",
    "shatterstone_basic": "Aimed stone", "beacon_fire_basic": "Light a hex",
    "barbed_tongue": "Shoot + pull", "ferry_signal": "Strike + rally"
}

func _card_line(button: Button, caption: String, y: int, colour: Color, font_size: int) -> void:
    var line := Label.new()
    line.mouse_filter = Control.MOUSE_FILTER_IGNORE
    line.text = caption
    line.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
    line.add_theme_font_size_override("font_size", font_size)
    line.add_theme_color_override("font_color", colour)
    line.set_anchors_preset(Control.PRESET_TOP_WIDE)
    line.position.y = y
    button.add_child(line)

func _action_card(button: Button, power: Dictionary, index: int, count: int) -> void:
    var selected: bool = power.id == _ability_id
    var once: bool = power.get("encounter", false)
    var instant: bool = power.targeting in ["self", "none"]
    var available: bool = power.usable
    var accent := GOLD if once else FRIEND
    var title := str(power.name)
    var width := (868.0 - 8 * (count - 1)) / count
    var font := button.get_theme_font("font")
    var points := 18
    while points > 11 and font.get_string_size(title, HORIZONTAL_ALIGNMENT_LEFT, -1, points).x > width - 10:
        points -= 1
    button.text = title
    button.custom_minimum_size.y = 92
    button.add_theme_font_size_override("font_size", points)
    button.add_theme_color_override("font_disabled_color", Color("baab95"))
    var top := "%d   %s" % [index + 1, str(ACTION_EFFECTS.get(power.id, "Use ability"))]
    var bottom := "Ends turn" if power.ends_turn else "Act again"
    if once: bottom = "Once · " + bottom
    if instant: bottom = "Instant · " + ("Ends turn" if power.ends_turn else "Act again")
    if not available:
        bottom = "Used" if power.get("spent", false) else "Unavailable"
        var remaining := int(power.get("cooldown_left", 0))
        if remaining > 0: bottom = "Cooldown · %d turn%s" % [remaining, "" if remaining == 1 else "s"]
        accent = Color("ac9e89")
    elif selected:
        var active := StyleBoxFlat.new()
        active.bg_color = Color("48334c")
        active.border_color = Color("edbfff")
        active.set_border_width_all(3)
        for key in ["normal", "hover", "pressed"]: button.add_theme_stylebox_override(key, active)
        bottom = "Esc · Back" if not _ability_step.is_empty() else "Esc · Cancel"
        accent = active.border_color
    _card_line(button, top, 8, accent, 12 if count > 5 else 14)
    _card_line(button, bottom, 62, accent, 11 if count > 5 else 13)

## The fight has started: the deployment help leaves the log and the battle help takes its place.
func _log_battle_help() -> void:
    _battle_help_due = false
    log_view.clear()
    _log("The battle begins. Click an enemy to walk up and strike it, a green hex to move, D to defend. Point at an action below for details. Choose a power, then click a lit hex. Instant powers fire on click.", DIM)
    if _hotseat(): _log("Two players share this screen. The turn line (top right) names whose stack acts; orders go to that side only.", DIM)

## Who acts first when a stack of each army has the same initiative, from the engine's state.ties.
func _ties_text() -> String:
    var ties: Dictionary = state.get("ties", {}) if state.get("ties") is Dictionary else {}
    if not ties.has("this_round"): return "Ties between the armies go by coin and change hands each round"
    return "Ties between the armies: %s acts first this round, %s next round" % [_mid(_side_name(str(ties.this_round))), _mid(_side_name(str(ties.get("next_round", ""))))]

## A side's name inside a sentence: "the enemy", "your army", "Player 1".
func _mid(text: String) -> String:
    return text.substr(0, 1).to_lower() + text.substr(1) if text.begins_with("The ") or text.begins_with("Your ") else text

func _hotseat() -> bool:
    return bool(state.get("hotseat", false))

## The side that gives orders now: "player" against the AI; in a hotseat battle
## whoever deploys, or whoever's stack acts.
func _side() -> String:
    if not _hotseat(): return "player"
    if _deploying(): return str(state.get("deploying_side", "player"))
    return str(state.get("actions_side", "player"))

## What every order carries as its `side` ("" against the AI: the engine's default).
func _order_side() -> String:
    return _side() if _hotseat() else ""

## The stack belongs to the side giving orders now.
func _mine(unit: Dictionary) -> bool:
    return str(unit.get("side", "player" if unit.get("player", false) else "enemy")) == _side()

## A human orders the active stack now (against the AI: the player's turn).
func _human_turn() -> bool:
    return bool(state.get("human_turn", false)) if _hotseat() else bool(state.get("player_turn", false))

func _side_name(side: String) -> String:
    return str(side_names.get(side, side))

func issue(action: String, cell := Vector2i.ZERO, from := Vector2i.ZERO) -> bool:
    if busy or state.is_empty() or state.result != "ongoing": return false
    if _reckless_turn() and action in ["move", "attack", "strike", "defend"]: return _refuse_reckless()
    var raw: String = bridge.strike(cell.x, cell.y, from.x, from.y, _order_side()) if action == "strike" else bridge.act(action, cell.x, cell.y, _order_side())
    var reply := _decode_reply(raw)
    if not reply.get("ok", false):
        _log(str(reply.get("error", "Action rejected.")), FOE)
        return false
    _clear_route()
    _consume(reply, action == "ai" and (_hotseat() or state.get("active_side", "") == "player"))
    return true

## Walk a chosen route; "strike" then attacks the enemy on `cell` from its end.
func issue_route(action: String, route: Array, cell := Vector2i.ZERO) -> bool:
    if busy or state.is_empty() or state.result != "ongoing": return false
    if _reckless_turn(): return _refuse_reckless()
    var reply := _decode_reply(bridge.route(action, JSON.stringify(route), cell.x, cell.y, _order_side()))
    if not reply.get("ok", false):
        _log(str(reply.get("error", "Route rejected.")), FOE)
        return false
    _clear_route()
    _consume(reply)
    return true

func _decode_reply(raw: String) -> Dictionary:
    var reply: Dictionary = JSON.parse_string(raw)
    if reply.get("ok", false):
        # Godot's JSON parser makes every number a float. Array equality is
        # type-sensitive, so normalize hex coordinates at this boundary.
        var cells: Array = reply.state.reachable + reply.state.attackable \
            + reply.state.get("deploy_zone", []) + reply.state.get("fieldwork_zone", []) + reply.state.get("attackable_obstacles", [])
        for obstacle in reply.state.get("obstacles", []): cells.append(obstacle.cell)
        for preview in reply.state.get("obstacle_previews", []):
            cells.append(preview.cell)
            if preview.has("best"): cells.append(preview.best)
            for option in preview.get("options", []):
                cells.append(option.from)
                cells.append_array(option.path)
        for event in reply.get("events", []):
            if event.has("cell"): cells.append(event.cell)
            if event.has("impact"): cells.append(event.impact)
            cells.append_array(event.get("cells", []))
        for ability in reply.state.get("active_abilities", []):
            cells.append_array(ability.get("targets", []))
            for pattern in ability.get("footprints", []):
                cells.append(pattern.target)
                cells.append_array(pattern.cells)
            for pattern in ability.get("scatter", []):
                cells.append(pattern.target)
                for risk in pattern.cells: cells.append(risk.cell)
            for entry in ability.get("strike_from", []):
                cells.append(entry.target)
                cells.append_array(entry.get("from", []))
            for entry in ability.get("slide", []):
                cells.append(entry.target)
                cells.append_array(entry.get("to", []))
        for zone in reply.state.get("zones", []): cells.append_array(zone.get("cells", []))
        for step in reply.state.get("free_steps", []): cells.append_array(step.get("targets", []))
        for entry in reply.state.get("reaction_fire", []): cells.append(entry.cell)
        for unit in reply.state.units: cells.append(unit.cell)
        for work in reply.state.get("fieldworks", []): cells.append(work.cell)
        for preview in reply.state.get("previews", []):
            cells.append(preview.cell)
            if preview.has("best"): cells.append(preview.best)
            for option in preview.get("options", []):
                cells.append(option.from)
                cells.append_array(option.path)
        for cell in cells:
            cell[0] = int(cell[0])
            cell[1] = int(cell[1])
    return reply

func _set_state(next: Dictionary) -> void:
    state = next
    units.clear()
    for unit in state.get("units", []): units[unit.key] = unit

func _consume(reply: Dictionary, used_auto := false) -> void:
    if playtest_events.has_connections():
        playtest_events.emit(reply.events, int(state.get("round", 1)), used_auto)
    busy = true
    var had_steps := _stepping()
    _incoming = reply.get("state", {})
    _ability_id = ""
    _ability_step = ""
    _ability_target = []
    _step_key = ""
    board.ability_mode = false
    board.set_hover("", "")
    _refresh()
    var strike := {}   # the attack event whose damage comes next
    var cast := {}     # the ability event whose shoves, statuses and obstacles come next
    _mad_key = str(state.get("active", "")) if state.get("mad_turn", false) else ""
    var exchanges := _due_exchanges(reply)
    var said := 0           # exchanges played so far
    var charging := ""      # the reckless stack whose own turn is playing ("" when none)
    var events: Array = reply.events
    var moved := ""         # the stack that last walked or was moved (a zone it sets off next, it entered)
    var shoved := false
    for index in events.size():
        var event: Dictionary = events[index]
        if event.type in ["move", "shove"]:
            moved = str(event.unit)
            shoved = event.type == "shove"
        elif event.type in ["end", "defend", "attack", "ability"]: moved = ""
        while said < exchanges.size() and int(exchanges[said].get("after_event", events.size())) <= index:
            await _play_exchange(exchanges[said])
            said += 1
        if event.get("auto", false) and charging.is_empty():
            charging = await _announce_charge(event)
        elif not event.get("auto", false) and not charging.is_empty():
            charging = ""
            board.highlight_key = ""
        match event.type:
            "blood_frenzy":
                if event.how == "pursue":
                    _log("%s can strike again with Blood Frenzy." % _unit_label(event.unit), GOLD, event.unit)
                elif int(event.healed) > 0:
                    _log("%s recovers %d HP from Blood Frenzy." % [_unit_label(event.unit), event.healed], GOLD, event.unit)
            "bitten":
                var cure := (" " + CURE_RULE + ".") if units.has(event.unit) and units[event.unit].player else ""
                _log("%s is BITTEN by %s and carries the rabies: %s.%s" % [_unit_label(event.unit), _unit_label(event.target), BITE_RULE, cure], MAD)
            "madness":
                _mad_key = event.unit
                var side := "Your" if units.has(event.unit) and units[event.unit].player else "The enemy's"
                _log("%s %s HAS GONE MAD from a rabid bite: it takes no orders this turn and attacks the nearest stack, friend or foe." % [side, _unit_label(event.unit)], MAD)
            "ability":
                cast = event
                if event.has("impact"): strike = event
                _log_ability(event)
            "status":
                if event.get("ability", "") == "consume":
                    _log("%s feeds on the fallen and gains 3 attack through its next turn." % _unit_label(event.unit), TEXT, event.unit)
                elif not str(event.get("condition", "")).is_empty(): _log_condition(event)
                else: _log("%s is under %s for %d turn%s." % [_unit_label(event.unit), str(event.get("ability_name", "an effect")), int(event.get("turns", 0)), "" if int(event.get("turns", 0)) == 1 else "s"], DIM, event.unit)
            "poison":
                strike = event
                cast = {}
            "zone_placed": _log_zone_placed(event)
            "zone":
                strike = event   # the damage that follows is the zone's
                cast = {}
                # Set off on the way (a walk, a throw) or at the start of its turn there.
                var how := "walks into" if moved == event.unit else "starts its turn in"
                if moved == event.unit and shoved: how = "is thrown into"
                _log("%s %s %s%s." % [_unit_label(event.unit), how, str(event.get("ability_name", event.get("kind", "a zone"))), _zone_owner_text(event)], TEXT, event.unit)
            "zone_expired": _log("%s%s goes out: its hexes are safe again." % [str(event.get("ability_name", event.get("kind", "A zone"))), _zone_owner_text(event)], DIM)
            "shove": _log_shove(event, cast)
            "obstacle_placed": _log("A %s now stands on the field: it blocks the hex until it is broken or removed." % str(event.get("kind", "obstacle")).replace("_", " "), DIM)
            "obstacle_cleared":
                var piece := str(event.get("kind", "obstacle")).replace("_", " ")
                if units.has(str(cast.get("unit", ""))): _log("%s removes the %s with %s: the hex is open." % [_unit_label(cast.unit), piece, str(cast.get("ability_name", "an ability"))], TEXT, cast.unit)
                else: _log("The %s is removed: the hex is open." % piece, DIM)
            "curse": _log("%s casts Binding Thread on %s: d6 = %d — %s." % [_unit_name(event.unit), _unit_name(event.target), int(event.roll), ("Bound and slowed" if event.get("slows", false) else "Weakened") if int(event.roll) >= 3 else "Resisted"], GOLD, event.target)
            "attack":
                strike = event
                cast = {}   # what follows is the blow's doing, not an earlier ability's
            "damage": _log_damage(event, strike)
            "obstacle_attack":
                strike = event
                cast = {}
            "obstacle_damage": _log_obstacle_damage(event, strike)
            "move": _log(("%s takes a free step." if event.get("free_step", false) else "%s moves.") % _unit_label(event.unit), DIM, event.unit)
            "defend": _log("%s defends: +25%% defence until its next turn (the stance carries into the next round)." % _unit_label(event.unit), DIM, event.unit)
        await board.animate(event, animation_speed)
    while said < exchanges.size():
        await _play_exchange(exchanges[said])
        said += 1
    if not charging.is_empty(): board.highlight_key = ""
    _set_state(reply.state)
    board.sync(state)
    if not _deploying(): _place_key = ""
    board.place_key = _place_key
    if not bridge.acknowledge(int(reply.ticket)):
        _log("Combat synchronization failed. Orders remain locked.", FOE)
        return
    busy = false
    if _battle_help_due and not _deploying() and state.result == "ongoing": _log_battle_help()
    if state.get("round", 1) > _last_round and state.result == "ongoing":
        _last_round = state.round
        _log("— Round %d —" % _last_round, GOLD)
    _sync_hotseat()
    if _stepping() and not had_steps and _human_turn() and not auto_battle:
        var far := 0
        for step in state.free_steps: far = maxi(far, int(step.get("distance", 0)))
        _log("FREE STEPS: %d of your stacks (ringed) may each walk up to %d hex%s now, drawing no shots or strikes. Click one, then a lit hex; Done (Enter) when finished." % [
            state.free_steps.size(), far, "" if far == 1 else "es"], GOLD)
    _refresh()
    if state.result != "ongoing":
        auto_battle = false
        auto_button.set_pressed_no_signal(false)
        _show_result()
    else:
        _schedule_ai()

## "Tarian (level 2) uses Far Shield on Woad Runners ×10." / "... : rolls 2 — it fails."
func _log_ability(event: Dictionary) -> void:
    var text := "%s uses %s" % [_unit_label(event.unit), str(event.get("ability_name", event.get("ability", "an ability")))]
    var target := str(event.get("target", ""))
    if units.has(target) and target != event.unit: text += " on " + _unit_label(target)
    if event.has("impact"):
        if not event.success: text += " — scatters out of play"
        elif event.impact == event.cell: text += " — direct hit"
        else: text += " — scatters one hex"
        _log(text + ".", GOLD, event.unit)
        return
    var roll := int(event.get("roll", 0))
    if roll > 0: text += ": rolls %d — %s" % [roll, "it takes hold" if event.get("success", true) else "it fails"]
    elif not event.get("success", true): text += " — it fails"
    _log(text + ".", GOLD, event.unit)

## What a condition does, in the words of the conditions table (docs/special_characters.md).
func _condition_rule(name: String) -> String:
    return str(Board.CONDITIONS.get(name, {}).get("rule", name))

## "slowed (walks at most 2 hexes) and weakened (deals half damage)".
func _condition_words(names: String) -> String:
    var parts: Array[String] = []
    for name in names.split(",", false): parts.append("%s (%s)" % [name, _condition_rule(name)])
    return " and ".join(parts)

## "Hoplite Post ×40 is SLOWED by Challenge: it walks at most 2 hexes until the end of its next turn."
## A mark names its marker: "… is MARKED by the Warden: −2 attack against anyone else, …".
func _log_condition(event: Dictionary) -> void:
    var condition := str(event.get("condition", ""))
    var turns := int(event.get("turns", 1))
    var lasting := "until the end of its next turn" if turns <= 1 else "for its next %d turns" % turns
    var source := str(event.get("ability_name", ""))
    if condition == "marked":
        var marker := _unit_name(str(event.get("target", "")))
        _log("%s is MARKED by %s%s %s: %s." % [_unit_label(event.unit), marker, (" (%s)" % source) if not source.is_empty() else "",
            lasting, _mark_rule(marker)], GOLD, event.unit)
        return
    var words: Array[String] = []
    var rules: Array[String] = []
    for name in condition.split(",", false):
        words.append(name.to_upper())
        rules.append(_condition_rule(name))
    _log("%s is %s%s %s: it %s." % [_unit_label(event.unit), " and ".join(words), (" by " + source) if not source.is_empty() else "",
        lasting, "; it ".join(rules)], GOLD, event.unit)

## What a mark does to the marked stack, naming its marker.
func _mark_rule(marker: String) -> String:
    return "−2 attack against anyone but %s, and if it strikes someone else %s strikes it at once" % [marker, marker]

## "Fire Pots (the Warden's): 3 hexes; enemies entering one or starting there take 6 damage and are weakened, this round and 2 more."
func _log_zone_placed(event: Dictionary) -> void:
    var cells: Array = event.get("cells", [])
    var zone := _zone_by_id(int(event.get("zone", -1)))
    var what := _zone_effect(zone if not zone.is_empty() else {"damage": event.get("damage", 0), "on_enter": true, "on_start": true,
        "conditions": str(event.get("condition", "")).split(",", false)})
    var rounds := int(event.get("turns", 0))
    _log("%s lays %s: %d hex%s where %s, this round%s." % [_unit_label(event.unit), str(event.get("ability_name", event.get("kind", "a zone"))),
        cells.size(), "" if cells.size() == 1 else "es", what, (" and %d more" % rounds) if rounds > 0 else " only"], GOLD, event.unit)

## " (the Warden's)" for a zone event: whose zone it is.
func _zone_owner_text(event: Dictionary) -> String:
    var zone := _zone_by_id(int(event.get("zone", -1)))
    var owner := str(zone.get("owner", event.get("unit", "")))
    return " (%s's)" % _unit_name(owner) if units.has(owner) else ""

## A zone by its id, in the state on screen or in the reply being played (a zone laid this reply).
func _zone_by_id(id: int) -> Dictionary:
    for zone in state.get("zones", []) + _incoming.get("zones", []):
        if int(zone.get("id", -2)) == id: return zone
    return {}

## "enemies entering or starting their turn there take 6 damage and are weakened (deals half damage)".
func _zone_effect(zone: Dictionary) -> String:
    var when: Array[String] = []
    if zone.get("on_enter", false): when.append("entering")
    if zone.get("on_start", false): when.append("starting their turn")
    var does: Array[String] = []
    if int(zone.get("damage", 0)) > 0: does.append("take %d damage" % int(zone.damage))
    var conditions: Array = zone.get("conditions", [])
    for name in conditions:
        if name == "poisoned": does.append("take 5 poison damage on each of their next 3 turns")
        else: does.append("are %s (%s)" % [str(name), _condition_rule(str(name))])
    if does.is_empty(): does.append("set it off")
    var effect := "%s %s there %s" % ["all stacks" if zone.get("affects_all", false) else "enemies", " or ".join(when) if not when.is_empty() else "there", " and ".join(does)]
    if zone.get("stops_walk", false): effect += ". Each marked hex ends an enemy walk"
    return effect

## "Levy Spearman ×30 is dragged 2 hexes closer." / "… is called 2 hexes back toward Promachos (its own side)."
## A slide: "… is thrown 3 hexes by the Hurler, to where he chose."; a swap: "… changes places with …".
func _log_shove(event: Dictionary, cast: Dictionary) -> void:
    var hexes: int = event.get("path", []).size()
    var far := "%d hex%s" % [hexes, "" if hexes == 1 else "es"]
    var caster := str(cast.get("unit", ""))
    var own: bool = units.has(caster) and units.has(event.unit) and caster != event.unit and units[caster].player == units[event.unit].player
    var how := str(event.get("how", "pull" if event.get("pull", false) else "push"))
    var text := ""
    if how == "swap":
        text = "%s changes places with %s" % [_unit_label(event.unit), _unit_name(caster)] if units.has(caster) and caster != event.unit else "%s changes places" % _unit_label(event.unit)
    elif how == "step_in": text = "%s steps into the hex it opened" % _unit_label(event.unit)
    elif how == "slide" and own: text = "%s is moved %s by %s, on its own side, to the hex %s chose" % [_unit_label(event.unit), far, _unit_name(caster), _unit_name(caster)]
    elif how == "slide": text = "%s is thrown %s by %s, to where %s chose" % [_unit_label(event.unit), far, _unit_name(caster), _unit_name(caster)] if units.has(caster) else "%s is thrown %s" % [_unit_label(event.unit), far]
    elif own and event.get("pull", false): text = "%s is called %s back toward %s, on its own side" % [_unit_label(event.unit), far, _unit_name(caster)]
    elif own: text = "%s is moved %s by %s, on its own side" % [_unit_label(event.unit), far, _unit_name(caster)]
    elif event.get("pull", false): text = "%s is dragged closer %s" % [_unit_label(event.unit), far]
    else: text = "%s is thrown back %s" % [_unit_label(event.unit), far]
    if hexes == 0: text = "%s does not move: the way is blocked" % _unit_label(event.unit)
    elif event.get("stopped_short", false): text += " and stops short: the way is blocked"
    _log(text + ".", TEXT, event.unit)

func _log_damage(event: Dictionary, strike: Dictionary) -> void:
    var victim: String = event.unit
    var kills := int(event.get("kills", 0))
    var left := int(event.get("remaining", 0))
    var outcome := "%d damage" % event.damage
    if units.has(victim) and units[victim].get("companion", false):
        # One figure with a health number: it is hurt or it falls, it is not "1 slain (1 left)".
        # The health is the one on its badge on the field, which the board counts down blow by blow.
        var health: int = board.shown_hp(victim) - int(event.damage)
        if left == 0: outcome += " — %s falls" % units[victim].name
        elif health > 0: outcome += " — %s is down to %d health" % [units[victim].name, health]
        else: outcome += " — %s still stands" % units[victim].name
    else:
        if kills > 0: outcome += ", %d slain" % kills
        outcome += " — stack destroyed" if left == 0 else " (%d left)" % left
    if int(strike.get("collision_pct", 0)) > 0:
        outcome += " (impact +%d%%)" % int(strike.collision_pct)
    if int(strike.get("combo_pct", 0)) > 0:
        outcome += " (combo +%d%%)" % int(strike.combo_pct)
    if strike.get("type") == "poison":
        _log("Poison hits %s for %s." % [_unit_label(victim), outcome], FOE, victim)
        return
    if strike.has("impact"):
        _log("%s hits %s for %s." % [strike.ability_name, _unit_label(victim), outcome], TEXT, victim)
        return
    if strike.get("type", "") == "zone" and strike.get("unit", "") == victim:
        _log("   » %s: %s." % [str(strike.get("ability_name", "the zone")), outcome], TEXT, victim)
        return
    if strike.get("punish", false) and strike.get("target", "") == victim and not strike.get("retaliation", false):
        _log("%s punishes %s for ignoring its mark (it attacked someone else): %s." % [_unit_label(strike.unit), _unit_label(victim), outcome], GOLD, strike.unit)
        return
    if event.get("bodyguard", false) and not strike.is_empty():
        _log("   » %s steps in front of %s and takes %s." % [_unit_label(victim), _unit_name(strike.target), outcome], TEXT, victim)
    elif strike.is_empty() or strike.target != victim:
        _log("%s takes %s." % [_unit_label(victim), outcome], TEXT, victim)
    elif strike.get("double_strike", false):
        _log("%s strikes %s again with War Note for %s." % [_unit_label(strike.unit), _unit_label(victim), outcome], GOLD, strike.unit)
    elif strike.retaliation:
        _log("   » retaliation: %s strikes back at %s: %s." % [_unit_label(strike.unit), _unit_label(victim), outcome], TEXT, strike.unit)
    else:
        var verb := "shoots" if strike.get("ranged", false) else "attacks"
        if strike.get("reaction", false): verb = "fires at the approaching"
        if strike.get("opportunity", false):
            _log("%s strikes %s as it steps out of reach: %s." % [_unit_label(strike.unit), _unit_label(victim), outcome], TEXT, strike.unit)
            return
        var pinned := " PINNED (+50%, no retaliation)" if strike.flanked else ""
        if strike.get("blocked", false): pinned += " through the ranks (blocked shot: half damage)"
        if strike.unit == _mad_key and not _mad_key.is_empty():
            var own_side: bool = units.has(strike.unit) and units.has(victim) and units[strike.unit].player == units[victim].player
            var why := "its own side" if own_side else "the nearest stack"
            _log("In its madness %s %s %s (%s)%s: %s." % [_unit_label(strike.unit), verb, _unit_label(victim), why, pinned, outcome], MAD)
            return
        _log("%s %s %s%s: %s." % [_unit_label(strike.unit), verb, _unit_label(victim), pinned, outcome], TEXT, strike.unit)

## "Woad Runners ×10 hack at the tree: 34 damage (26 / 60 left)."
func _log_obstacle_damage(event: Dictionary, strike: Dictionary) -> void:
    var piece := _obstacle_at(event.cell)
    var kind := str(piece.get("kind", "obstacle")).replace("_", " ")
    var left := int(event.get("remaining", 0))
    var shot: bool = strike.get("ranged", false) and strike.get("type", "") == "obstacle_attack"
    var outcome := "%d damage" % int(event.damage)
    if left <= 0: outcome += " — the %s is %s and the hex is open" % [kind, "cut down" if kind == "tree" else "destroyed"]
    else: outcome += " (%d / %d left)" % [left, int(piece.get("max_hp", left))]
    _log("%s %s the %s: %s." % [_unit_label(event.unit), "shoots" if shot else "hacks at", kind, outcome], TEXT, event.unit)

## The obstacle (tree, barricade, stakes) on `cell`, or {}.
func _obstacle_at(cell: Array) -> Dictionary:
    if cell.is_empty(): return {}
    for piece in state.get("obstacles", []):
        if int(piece.cell[0]) == int(cell[0]) and int(piece.cell[1]) == int(cell[1]): return piece
    return {}

func _fieldwork_total() -> int:
    var stock: Dictionary = state.get("fieldwork_stock", {})
    return int(stock.get("barricade", 0)) + int(stock.get("stakes", 0))

func _unit_name(key: String) -> String:
    return units[key].name if units.has(key) else key

func _unit_label(key: String) -> String:
    if not units.has(key): return key
    if units[key].get("companion", false): return "%s (level %d)" % [units[key].name, int(units[key].level)]
    return "%s ×%d" % [units[key].name, units[key].count]

## The warning for every exposed companion, longest wording first:
## "Ushari is exposed to Brigands ×12, Grey Wolves ×8", then "Ushari is exposed
## to 2 enemy stacks", then the names alone. [] when nobody is exposed.
func _companion_warnings() -> Array:
    var full: Array[String] = []
    var counted: Array[String] = []
    var exposed: Array[String] = []
    for unit in state.get("units", []):
        if not _mine(unit) or not unit.get("companion", false) or int(unit.count) <= 0 or unit.get("hidden", false): continue
        var threats: Array = unit.get("threats", [])
        if threats.is_empty(): continue
        var names: Array[String] = []
        for key in threats: names.append(_unit_label(key))
        var guard := "" if str(unit.get("bodyguard", "")).is_empty() else " (a bodyguard takes half of melee blows)"
        full.append("%s is exposed to %s%s" % [unit.name, ", ".join(names), guard])
        counted.append("%s is exposed to %d enemy stack%s%s" % [unit.name, threats.size(), "" if threats.size() == 1 else "s", " (has a bodyguard)" if not guard.is_empty() else ""])
        exposed.append(str(unit.name))
    if full.is_empty(): return []
    var out: Array = []
    var red := Board.DANGER_COLOR.to_html(false)
    for wording in ["; ".join(full), "; ".join(counted), "Exposed to enemy stacks: %s" % ", ".join(exposed),
            "%d of your characters are exposed to enemy stacks" % exposed.size()]:
        out.append("[color=#%s]⚠ %s.[/color]" % [red, wording])
    return out

func _refresh() -> void:
    # No move range while orders are given, nor on a reckless stack's own turn.
    board.locked = busy or auto_battle or _opening() > 0 or _deploying() or _reckless_turn()
    board.queue_redraw()
    var ongoing: bool = state.get("result", "") == "ongoing"
    if ongoing:
        var player_turn: bool = state.get("player_turn", false)
        var whose := "YOUR TURN" if player_turn and not auto_battle else ("AUTO-BATTLE" if player_turn else "ENEMY TURN")
        if _hotseat():
            # Two humans: name the side whose stack acts, so the right player takes the mouse.
            player_turn = str(state.get("active_side", "player")) == "player"
            whose = "%s'S TURN%s" % [_side_name(str(state.get("active_side", "player"))).to_upper(), " (AUTO-BATTLE)" if auto_battle else ""]
        elif state.get("skirmish") != null and not player_turn: whose = "%s'S TURN" % _side_name("enemy").to_upper()
        if _deploying() and _hotseat():
            turn_label.text = "BEFORE BATTLE  ·  %s DEPLOYS" % _side_name(_side()).to_upper()
            turn_label.add_theme_color_override("font_color", FRIEND if _side() == "player" else FOE)
        elif _deploying():
            turn_label.text = "BEFORE BATTLE  ·  DEPLOY" + ("  ·  AMBUSH: ENEMY MOVES FIRST" if state.get("enemy_first", false) else "")
            turn_label.add_theme_color_override("font_color", FOE if state.get("enemy_first", false) else GOLD)
        elif _opening() > 0:
            turn_label.text = "BEFORE BATTLE   ·   MARSHAL: CHOOSE WHO ACTS FIRST"
            turn_label.add_theme_color_override("font_color", GOLD)
        elif state.get("mad_turn", false):
            turn_label.text = "ROUND %d   ·   %s HAS GONE MAD" % [state.get("round", 1), _unit_label(state.get("active", "")).to_upper()]
            turn_label.add_theme_color_override("font_color", MAD)
        elif _reckless_turn():
            turn_label.text = "ROUND %d   ·   %s CHARGES ON HIS OWN" % [state.get("round", 1), _unit_name(state.get("active", "")).to_upper()]
            turn_label.add_theme_color_override("font_color", CHARGE)
        else:
            turn_label.text = "%s   ·   %s   ·   ROUND %d" % [whose, _unit_label(state.get("active", "")), state.get("round", 1)]
            turn_label.add_theme_color_override("font_color", FRIEND if player_turn else FOE)
    _build_abilities()
    _build_initiative()
    defend.disabled = busy or auto_battle or not _human_turn() or not ongoing or _reckless_turn()
    begin_button.visible = (_opening() > 0 or _deploying()) and ongoing
    var choosing := _opening() > 0 and not _deploying() and ongoing
    _marshal_panel.visible = choosing
    var button_parent: Node = _marshal_panel if choosing else self
    if begin_button.get_parent() != button_parent: begin_button.reparent(button_parent)
    begin_button.position = Vector2(660, 684) if choosing else (Vector2(830, 707) if _arena else Vector2(830, 458))
    begin_button.size = Vector2(380, 48) if choosing else Vector2(400, 46)
    var placed := "Finish placement · start the battle · Enter"
    if _hotseat() and _side() == "player": placed = "Finish placement · hand over to %s · Enter" % _side_name("enemy")
    begin_button.text = placed if _deploying() else ("Pick your starter above" if _orders.is_empty() else "Begin with %s · Enter" % _unit_name(_orders[0]))
    if _arena: _refresh_actions(ongoing)
    _marshal_help.text = "1. Click a troop below to choose who acts first.\n2. Press Begin to enter the battlefield and move on green hexes.\nYour Marshal skill beats every enemy's initiative roll. Choose up to %d." % _opening()
    var chosen_names: Array[String] = []
    for key in _orders: chosen_names.append(_unit_name(key))
    _marshal_selection.text = "No starter selected. Click a troop above." if chosen_names.is_empty() else "YOUR OPENING ORDER: " + " → ".join(chosen_names) + "\nClick a selected troop again to remove it. Round 2 uses the dice order."
    _orders_scroll.visible = _opening() > 0 and not _deploying() and ongoing
    skip_orders_button.visible = _orders_scroll.visible
    skip_orders_button.disabled = busy
    _refresh_order_choices()
    _fieldwork_box.visible = _deploying() and ongoing and _fieldwork_total() > 0
    if int(state.get("fieldwork_stock", {}).get(_fieldwork_kind, 0)) == 0:
        _fieldwork_kind = "stakes" if int(state.get("fieldwork_stock", {}).get("stakes", 0)) > 0 else "barricade"
    for button in _fieldwork_box.get_children():
        var kind: String = button.name
        var stock := int(state.get("fieldwork_stock", {}).get(kind, 0))
        var used := 0
        for work in state.get("fieldworks", []):
            if work.kind == kind: used += 1
        button.text = ("› " if kind == _fieldwork_kind else "") + kind.capitalize() + "  ·  %d / %d placed" % [used, stock]
        button.disabled = busy or stock == 0
        button.tooltip_text = "Blocks movement and all arrows." if kind == "barricade" else "Blocks movement; arrows pass over it."
    # Once the battle is over only the way out is left: no greyed orders above it.
    defend.visible = not begin_button.visible and ongoing and not _stepping()
    steps_done.visible = ongoing and _stepping()
    steps_done.disabled = busy or auto_battle or not _human_turn()
    retreat.visible = ongoing
    auto_button.visible = ongoing
    begin_button.disabled = busy or (_opening() > 0 and not _deploying() and _orders.is_empty())
    retreat.disabled = busy or not ongoing
    auto_button.disabled = not ongoing or _opening() > 0 or (_hotseat() and _deploying())
    auto_button.tooltip_text = "Choose or explicitly skip Marshal orders before enabling auto-battle." if _opening() > 0 else "Auto-battle: the AI commands your stacks until you untick it."
    if _hotseat():
        auto_button.text = "Auto · %s" % _side_name(_side())
        auto_button.tooltip_text = "Each player places their own stacks first." if _deploying() else "Auto-battle: the AI commands this side's stacks. Applies to the side whose turn it is now; the other side keeps its own setting."
    _update_inspection()
    _update_legend()
    _update_status()

## The key under the buttons: what the colours and marks now on the board mean.
func _update_legend() -> void:
    var ongoing: bool = state.get("result", "") == "ongoing"
    legend.visible = ongoing and not (_arena and log_view.visible) and not (_opening() > 0 and not _deploying())
    if not legend.visible: return
    var lines: Array[String] = []
    var gold := GOLD.to_html(false)
    if _deploying():
        lines.append("[color=#%s]Gold border, a dot on each hex[/color] = your deployment zone: your stacks may stand only there." % gold)
        if _fieldwork_total() > 0: lines.append("[color=#b9b27c]Ochre hexes[/color] = where barricades and stakes may be built.")
        if _hotseat(): lines.append("The other army is not shown until both sides have placed theirs.")
        elif state.get("skirmish") != null: lines.append("%s's army already stands where it will start." % _side_name("enemy"))
        _fit_text(legend, ["\n".join(lines)], [14, 13, 12, 11, 10] if _arena else [12, 11, 10], legend.size.y)
        return
    if _stepping() and _ability_id.is_empty():
        lines.append("[color=#80c8c0]Ringed stacks[/color] may take a free step · [color=#d79be6]pink hexes[/color] = where the chosen one may step.")
    elif not _ability_id.is_empty():
        lines.append("[color=#d79be6]Pink hexes[/color] = %s." % ("where to strike from" if _ability_step == "from" else ("where to put it" if _ability_step == "to" else "where %s may be used" % str(_active_ability(_ability_id).get("name", "the ability")))))
    else:
        lines.append("[color=#8fd6a0]Green[/color] = the acting stack can walk there · [color=#e0735a]red[/color] = can attack")
    var kinds := {}
    var guarded := false
    var chipped := false
    for unit in state.get("units", []):
        if int(unit.count) <= 0 or unit.get("hidden", false): continue
        for area in Board.aura_areas(unit): kinds[area.kind] = true
        guarded = guarded or not str(unit.get("bodyguard", "")).is_empty()
        chipped = chipped or not Board.effect_chips(unit).is_empty()
    if not kinds.is_empty():
        var words: Array[String] = []
        for kind in ["defence", "attack", "speed", "hinder"]:
            if kinds.has(kind): words.append("[color=#%s]%s[/color]" % [Board.AURA_COLORS[kind].to_html(false), Board.AURA_WORDS[kind]])
        lines.append("Outlined area = an aura's reach: %s" % " · ".join(words))
    if guarded:
        lines.append("[color=#%s]Gold shield[/color] = bodyguard: takes half the melee blows aimed at the character beside it" % gold)
    if not board.zones().is_empty():
        lines.append("Tinted hexes = a zone (plate: rounds left): set off by the other side's stacks")
    var held := {}
    var marked := false
    for unit in state.get("units", []):
        if int(unit.count) <= 0 or unit.get("hidden", false): continue
        for name in unit.get("conditions", []): held[str(name)] = true
        marked = marked or not str(unit.get("marked_by", "")).is_empty()
    if not held.is_empty() or marked:
        var words: Array[String] = []
        for name in Board.CONDITIONS:
            if held.has(name): words.append("[color=#%s]%s[/color]" % [Color(Board.CONDITIONS[name].bg).lightened(0.3).to_html(false), Board.CONDITIONS[name].tag])
        if marked: words.append("[color=#f8c840]target sign[/color] = marked (its marker wears the same)")
        lines.append(" · ".join(words) + " · point at a stack: what they do")
    if chipped:
        lines.append("Chips: D defence · A attack · S speed · M moves · %% damage, [color=#%s]+ raised[/color] [color=#%s]− lowered[/color] (point at a stack for numbers)" % [Board.BONUS_COLOR.to_html(false), Board.PENALTY_COLOR.to_html(false)])
    _fit_text(legend, ["\n".join(lines)], [14, 13, 12, 11, 10] if _arena else [12, 11, 10], legend.size.y)   # zones, conditions and marks add lines: shrink to fit

# ── Turn order bar ────────────────────────────────────────────────────────────

func _show_arena_order() -> void:
    if _deploying() and _hotseat():
        order_caption.text = "Initiative revealed after both players deploy"
        return
    var upcoming: Array[String] = []
    for slot in state.get("initiative", []):
        if slot.acted or not units.has(slot.key): continue
        if not _deploying() and slot.key == state.active: continue
        var unit: Dictionary = units[slot.key]
        var owner := _side_name(unit.side) if _hotseat() else ("You" if unit.player else "AI")
        upcoming.append("%s · %s (%d)" % [owner, unit.name, unit.initiative_score])
        if upcoming.size() == 2: break
    if upcoming.is_empty():
        order_caption.text = "Last turn of this round"
    else:
        order_caption.text = ("FIRST   " if _deploying() else "NEXT   ") + "   →   ".join(upcoming)

func _build_initiative() -> void:
    for child in initiative.get_children():
        initiative.remove_child(child)
        child.queue_free()
    _band_note.visible = state.get("result", "") != "ongoing" and not state.is_empty()
    if _arena: order_caption.visible = not _band_note.visible
    if _band_note.visible:
        # No turns left to show: the band says what the battle cost each side.
        order_caption.text = "THE BATTLE IS OVER · what it cost"
        var costs: Array[String] = []
        for side in ["player", "enemy"]:
            var record: Dictionary = state.get("battle", {}).get("sides", {}).get(side, {})
            if record.is_empty(): continue
            var cost := "%s: %d of %d troops lost" % [_side_name(side), int(record.get("troops_lost", 0)), int(record.get("troops", 0))]
            if int(record.get("characters", 0)) > 0: cost += ", %d of %d special character%s fallen" % [int(record.get("characters_fallen", 0)), int(record.characters), "" if int(record.characters) == 1 else "s"]
            costs.append(cost)
        _band_note.text = "\n".join(costs)
        return
    if _arena:
        _show_arena_order()
        return
    var slots := 0
    var order: Array = []
    if _opening() > 0: order.append_array(_orders)
    for slot in state.get("initiative", []):
        if units.get(slot.key, {}).get("hidden", false): continue   # hotseat deployment: the other side's army stays unseen
        if not slot.acted and units.has(slot.key) and slot.key not in order: order.append(slot.key)
    for key in order:
        initiative.add_child(_portrait(key, slots == 0, false, slots + 1))
        slots += 1
    order_caption.text = ("ROUND 1 PREVIEW · Marshal choices first, then speed + d6" if _opening() > 0 else "TURN ORDER · Speed + d6, highest total first") \
        + " · %s · Same-side ties keep army order" % _ties_text()
    var next: Array = state.get("next_round", [])
    if not next.is_empty() and slots < 16:
        var divider := Label.new()
        divider.text = "ROUND\n%d" % (int(state.round) + 1)
        divider.custom_minimum_size = Vector2(54, 70)
        divider.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
        divider.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
        divider.add_theme_font_size_override("font_size", 12)
        divider.add_theme_color_override("font_color", DIM)
        initiative.add_child(divider)
        var next_place := 0
        for key in next:
            if slots >= 16: break
            if units.get(key, {}).get("hidden", false): continue
            next_place += 1
            initiative.add_child(_portrait(key, false, true, next_place))
            slots += 1

func _portrait(key: String, active: bool, upcoming := false, place := 1) -> Control:
    var unit: Dictionary = units[key]
    var frame := Panel.new()
    frame.name = ("Next_" if upcoming else "Turn_") + key
    frame.custom_minimum_size = Vector2(62, 70)
    var who := _unit_label(key) + ((" · " + str(unit.get("style", ""))) if unit.get("sc_class", "") != "" else "")
    frame.tooltip_text = "%s · %s · Speed %d + d6 %d = initiative %d (highest acts first)" % [who, _owner_text(unit) if state.get("skirmish") != null else ("yours" if unit.player else "enemy"), unit.speed, int(unit.get("initiative_roll", 0)), int(unit.get("initiative_score", unit.speed))]
    if unit.get("bitten", false): frame.tooltip_text += "\nBITTEN (rabies): " + BITE_RULE + "."
    if unit.get("reckless", false): frame.tooltip_text += "\nRECKLESS: " + RECKLESS_RULE
    for name in Board.condition_names(unit): frame.tooltip_text += "\n%s: %s." % [str(name).to_upper(), _condition_rule(str(name))]
    if not str(unit.get("marked_by", "")).is_empty(): frame.tooltip_text += "\nMARKED: " + _mark_rule(_unit_name(str(unit.marked_by))) + "."
    var style := StyleBoxFlat.new()
    style.bg_color = Color("26372c") if unit.player else Color("3f2320")
    style.border_color = GOLD if active else (FRIEND if unit.player else FOE)
    style.set_border_width_all(3 if active else 1)
    frame.add_theme_stylebox_override("panel", style)
    frame.modulate = Color(1, 1, 1, 0.62) if upcoming else Color.WHITE
    if Board.uses_token(unit):
        # A class character: the same token as on the board (side colour, name letters, style mark).
        var token := Board.make_token(unit)
        token.position = Vector2(31, 27)
        token.scale = Vector2.ONE * 0.84
        frame.add_child(token)
    else:
        var picture := TextureRect.new()
        picture.texture = Board.unit_texture(unit.id)
        picture.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
        picture.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
        picture.texture_filter = CanvasItem.TEXTURE_FILTER_LINEAR_WITH_MIPMAPS
        picture.position = Vector2(4, 2)
        picture.size = Vector2(54, 48)
        picture.flip_h = not unit.player
        picture.mouse_filter = Control.MOUSE_FILTER_IGNORE
        frame.add_child(picture)
    var count := Label.new()
    count.text = "%d+%d=%d" % [int(unit.speed), int(unit.get("initiative_roll", 0)), int(unit.get("initiative_score", unit.speed))]
    count.position = Vector2(0, 48)
    count.size = Vector2(62, 20)
    count.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
    count.add_theme_font_size_override("font_size", 13)
    count.add_theme_color_override("font_color", FRIEND if unit.player else FOE)
    count.mouse_filter = Control.MOUSE_FILTER_IGNORE
    frame.add_child(count)
    var number := Label.new()
    number.text = str(place)
    number.position = Vector2(3, 0)
    number.add_theme_font_size_override("font_size", 14)
    number.add_theme_color_override("font_color", GOLD)
    number.add_theme_color_override("font_outline_color", Color.BLACK)
    number.add_theme_constant_override("outline_size", 5)
    number.mouse_filter = Control.MOUSE_FILTER_IGNORE
    frame.add_child(number)
    if unit.get("bitten", false):
        var bite := Board._bite_mark()
        bite.position = Vector2(52, 10)
        bite.visible = true
        frame.add_child(bite)
    if _opening() > 0 and unit.player and not upcoming:
        frame.mouse_default_cursor_shape = Control.CURSOR_POINTING_HAND
        frame.tooltip_text += " · Click to choose or remove a Marshal opening order"
        frame.gui_input.connect(func(event: InputEvent):
            if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
                _toggle_order(unit.cell)
                frame.accept_event())
    frame.mouse_entered.connect(func():
        board.highlight_key = key
        _hover_key = key
        board.queue_redraw()
        _update_inspection())
    frame.mouse_exited.connect(func():
        board.highlight_key = ""
        _hover_key = ""
        board.queue_redraw()
        _update_inspection())
    return frame

# ── Stack inspection ──────────────────────────────────────────────────────────

## How tall the unit panel may be: down to the row of ability buttons and Defend.
func _inspection_room() -> float:
    return 310.0 if _arena else 284.0

## Shows `text` in the unit panel at the largest size (from `largest` down to 12)
## at which all of it fits; only when even 12 is too much does the panel scroll.
## Shows in `label` the first of `texts` that fits `room` pixels of height at one
## of the font `sizes` (largest first; a text is tried at every size before the
## next, shorter, text). Returns which text it was, or -1 when none fits (the
## last one then stands at the smallest size).
func _fit_text(label: RichTextLabel, texts: Array, sizes: Array, room: float) -> int:
    for index in texts.size():
        label.text = str(texts[index])
        for font_size in sizes:
            for font in ["normal_font_size", "bold_font_size"]: label.add_theme_font_size_override(font, font_size)
            if label.get_content_height() <= room: return index
    return -1

## The status line: `text` whole if it fits its two lines, else `brief` (when
## given), else `text` without its last " · " parts, an ellipsis in their place:
## it never ends in the middle of a sentence.
func _show_status(text: String, brief := "") -> void:
    var texts: Array = [text]
    if not brief.is_empty(): texts.append(brief)
    var parts := (brief if not brief.is_empty() else text).split(" · ")
    for keep in range(parts.size() - 1, 0, -1): texts.append(" · ".join(parts.slice(0, keep)) + " · …")
    _fit_text(status, texts, [15, 14, 13, 12], STATUS_ROOM)
    # One line sits in the middle of the strip, two fill it.
    status.position.y = 623.0 + maxf(0.0, (STATUS_ROOM - status.get_content_height()) / 2.0)
    status.size.y = STATUS_ROOM

## The warning over the field: every exposed character with the stacks that can
## reach it, on one line if it fits, on two small ones if not; when even that is
## too much, how many stacks instead of their names.
func _show_warning(texts: Array) -> void:
    warning.size.y = WARNING_LINE
    _warning_back.hide()
    if texts.is_empty() or str(texts[0]).is_empty():
        warning.text = ""
        return
    if _fit_text(warning, [texts[0]], [14, 13, 12], WARNING_LINE) != 0:
        warning.size.y = WARNING_ROOM
        _fit_text(warning, texts, [13, 12], WARNING_ROOM)
    _warning_back.size = Vector2(warning.size.x + 12, minf(WARNING_ROOM, warning.get_content_height()) + 6.0)
    _warning_back.show()

func _show_inspection(text: String, largest := 16) -> void:
    inspection.text = text
    inspection.scroll_active = false
    for font_size in range(largest, 10, -1):
        for font in ["normal_font_size", "bold_font_size"]: inspection.add_theme_font_size_override(font, font_size)
        if inspection.get_content_height() <= inspection.size.y: return
    inspection.scroll_active = true

func _update_inspection() -> void:
    inspection.size.y = _inspection_room()
    var focus_power := _ability_hover
    if focus_power.is_empty() and _hover_key.is_empty(): focus_power = _ability_id
    if _arena and not focus_power.is_empty():
        var power := _active_ability(focus_power)
        if not power.is_empty():
            var hint := "Applies immediately" if power.targeting in ["none", "self"] else _aim_hint(power)
            if not power.usable: hint = str(power.get("reason", "Unavailable"))
            var description := str(power.description).trim_prefix("Once a battle. ")
            _show_inspection("[font_size=22][b][color=#f7d580]%s[/color][/b][/font_size]\n%s\n\n%s\n\n[color=#%s]%s[/color]" % [
                power.name, _ability_facts(power).capitalize(), description, (FRIEND if power.usable else FOE).to_html(false), hint], 17)
            return
    if _opening() > 0 and not _deploying():
        inspection.size.y = 110
        _show_inspection("[color=#f7d580][b]MARSHAL · OPENING ORDERS[/b][/color]\nChoose up to %d friendly stacks below, on the board, or in the turn bar. They act first in your chosen order.\nThis selects who acts; move on green hexes after starting. Round 2 uses the dice order." % _opening(), 14)
        return
    if _deploying():
        var unit: Dictionary = units.get(_hover_key, {})
        if not unit.is_empty() and int(unit.count) > 0:
            if _fieldwork_total() > 0: inspection.size.y = 168
            _inspect(unit)
            return
        var lines: Array[String] = ["[color=#f7d580][b]DEPLOYMENT[/b][/color]",
            "Your deployment zone is the part of the field inside the gold border. Click one of your stacks, then a hex of the zone to stand it there (click another of your stacks to swap them). Right-click or Esc puts it down.",
            "Press Enter to start the battle."]
        if _hotseat():
            lines[0] = "[color=#f7d580][b]DEPLOYMENT · %s[/b][/color]" % _side_name(_side()).to_upper()
            lines[2] = "The other army stays hidden until both sides have placed theirs. " + ("Finish placement (Enter) hands the screen to %s." % _side_name("enemy") if _side() == "player" else "Finish placement (Enter) starts the battle.")
        if state.get("enemy_first", false):
            lines.append("[color=#%s][b]AMBUSH[/b]: the enemy acts first in round one. Keep companions behind your troops.[/color]" % FOE.to_html(false))
        if state.get("obstacles", []).any(func(piece): return not piece.get("fieldwork", false)):
            lines.append("Trees block movement and arrows. Any stack can cut one down (a shooter needs a clear line); a felled tree opens its hex.")
        if _fieldwork_total() > 0:
            lines.append("[color=#f7d580]FIELDWORKS[/color]: choose one below, then click an ochre hex with no stack picked up. Barricades block arrows, stakes only movement. Right-click a piece to recover it.")
            inspection.size.y = 168
        _show_inspection("\n".join(lines), 14)
        return
    if state.get("result", "") != "ongoing" and not state.is_empty(): return
    for key in [_hover_key, _pinned_key, state.get("active", "")]:
        if units.has(key) and int(units[key].count) > 0:
            _inspect(units[key])
            return

func _inspect(unit: Dictionary) -> void:
    var colour := FRIEND if unit.player else FOE
    var lines: Array[String] = []
    var acting := "FIRST TO ACT, unless your orders say otherwise" if _opening() > 0 else ("FIRST TO ACT once the battle starts" if _deploying() else "ACTING NOW")
    var tag := acting if unit.key == state.get("active", "") and not (_arena and _deploying()) else ("kept on screen · right-click empty ground to release" if unit.key == _pinned_key else "")
    var companion: bool = unit.get("companion", false)
    var class_character := not str(unit.get("sc_class", "")).is_empty()
    if companion:
        # A class character wears its side's colour everywhere; a campaign companion keeps its gold.
        lines.append("[font_size=21][b][color=#%s]%s[/color][/b][/font_size]" % [(colour if class_character else GOLD).to_html(false), unit.name])
        var role := "Companion"
        if class_character:
            var style := str(unit.get("style", ""))
            role = "%s · %s" % [_owner_text(unit), style.capitalize() if not style.is_empty() else "Special character"]
            if Board.STYLE_HELP.has(style): role += " (%s)" % Board.STYLE_HELP[style]
        lines.append("[color=#%s]%s · level %d%s[/color]" % [DIM.to_html(false), role, int(unit.level), ("  ·  " + tag) if not tag.is_empty() else ""])
        lines.append("Health  %d / %d  ·  single fighter" % [unit.hp, unit.unit_hp])
    else:
        lines.append("[font_size=21][b][color=#%s]%s ×%d[/color][/b][/font_size]" % [colour.to_html(false), unit.name, unit.count])
        lines.append("[color=#%s]%s%s[/color]" % [DIM.to_html(false), _owner_text(unit), ("  ·  " + tag) if not tag.is_empty() else ""])
        lines.append("Health  %d / %d on the top creature  ·  %d total" % [unit.get("hp_left", unit.unit_hp), unit.unit_hp, unit.hp])
    lines.append("Attack %d  ·  Defence %d  ·  Resistance %d%%  ·  Damage %d–%d each" % [unit.attack, unit.defense, int(unit.get("resistance", 0)), unit.get("min_damage", 0), unit.get("max_damage", 0)])
    lines.append("Speed %d (turn order)  ·  Moves %d hexes" % [unit.speed, unit.get("move", 0)])
    if "witch_knife" in unit.get("abilities", []):
        lines.append("Knife: 4–7 physical damage (+1 per level); adjacent targets only.")
    elif unit.ranged and unit.get("engaged", false):
        lines.append("[color=#%s]ENGAGED: an enemy is next to it — it cannot shoot, only fight hand to hand (half damage)[/color]" % FOE.to_html(false))
    elif unit.ranged: lines.append("Ranged  ·  %d / %d shots  ·  no retaliation when shooting  ·  half damage hand to hand" % [unit.shots, unit.get("shots_max", unit.shots)])
    if unit.get("readied_shot", false) and int(unit.get("shots", 0)) > 0:
        lines.append("[color=#%s]Readied shot: fires once a round at an enemy moving closer[/color]" % GOLD.to_html(false))
    elif not unit.ranged: lines.append("Melee  ·  attacks adjacent stacks only")
    # What the chips on the stack stand for, in numbers.
    var raised := Board.BONUS_COLOR.to_html(false)
    if unit.get("defending", false):
        lines.append("[color=#%s][b]D+[/b] DEFENDING: +25%% defence until its next turn[/color]" % raised)
    var from_auras := _aura_text(unit)
    if not from_auras.is_empty():
        var lowered: bool = "−" in from_auras and not "+" in from_auras
        lines.append("[color=#%s]From auras nearby: %s[/color]" % [Board.PENALTY_COLOR.to_html(false) if lowered else raised, from_auras])
    for entry in unit.get("statuses", []):
        var turns := int(entry.get("turns", 0))
        var condition := str(entry.get("condition", ""))
        var lasting := "until the end of its next turn" if turns <= 1 else "for its next %d turns" % turns
        if condition == "poisoned":
            lines.append("[color=#c3ea69][b]POISON[/b] · %d damage at turn start · %d hit%s left[/color]" % [_resisted(5, unit), turns, "" if turns == 1 else "s"])
        elif condition == "marked":
            var marker := _unit_name(str(entry.get("marker", unit.get("marked_by", ""))))
            lines.append("[color=#%s][b]MARKED[/b] by %s (%s): %s, %s[/color]" % [GOLD.to_html(false), marker, str(entry.get("name", "")), _mark_rule(marker), lasting])
        elif not condition.is_empty():
            for name in condition.split(",", false):
                var info: Dictionary = Board.CONDITIONS.get(name, {})
                lines.append("[color=#%s][b]%s[/b] (%s): %s, %s[/color]" % [Color(info.get("bg", Board.OTHER_COLOR)).lightened(0.35).to_html(false), name.to_upper(), str(entry.get("name", "")), _condition_rule(name), lasting])
            if not Board.modifier_text(entry).is_empty():
                lines.append("[color=#%s]%s: %s[/color]" % [Board.OTHER_COLOR.to_html(false), str(entry.get("name", entry.get("id", ""))), _modifier_text(entry)])
        else:
            var until := " or until its next blow" if entry.get("until_strike", false) else ""
            lines.append("[color=#%s]%s: %s · %d more turn%s%s[/color]" % [Board.OTHER_COLOR.to_html(false), str(entry.get("name", entry.get("id", ""))), _modifier_text(entry), turns, "" if turns == 1 else "s", until])
    var marking: Array[String] = []
    for other in state.get("units", []):
        if str(other.get("marked_by", "")) == unit.key and int(other.count) > 0: marking.append(_unit_label(other.key))
    if not marking.is_empty():
        lines.append("[color=#%s]Has marked %s: %s[/color]" % [GOLD.to_html(false), ", ".join(marking), "it has −2 attack against anyone but %s, and is struck at once if it attacks someone else" % unit.name])
    if unit.get("immobilized_once", false) and not "immobilized" in unit.get("conditions", []):
        lines.append("[color=#%s]Was immobilized once: it cannot be immobilized again this battle[/color]" % DIM.to_html(false))
    for zone in _zones_against(unit.cell, unit):
        if not zone.get("on_start", false): continue
        var does: Array[String] = []
        if int(zone.get("damage", 0)) > 0: does.append("takes %d damage" % _zone_damage(zone, unit))
        for name in zone.get("conditions", []): does.append("is %s" % str(name))
        lines.append("[color=#%s]Stands in %s: at the start of its turn it %s[/color]" % [FOE.to_html(false), str(zone.get("ability_name", zone.get("kind", ""))), " and ".join(does) if not does.is_empty() else "sets it off"])
    if int(unit.get("aura_radius", 0)) > 0:
        lines.append("[color=#%s]Aura (blue outline): stacks within %d hex get +%d defence while %s stands[/color]" % [GOLD.to_html(false), int(unit.aura_radius), int(unit.aura_defense), unit.name])
    for ability in unit.get("ability_list", []):
        if _arena and unit.key == state.get("active", "") and ability.kind == "active" and _ability_id.is_empty() and not _deploying() and _human_turn():
            continue  # The action bar already lists these. Keep auras in the inspector.
        if unit.key == state.get("active", "") and not _ability_id.is_empty() and ability.id != _ability_id:
            continue
        lines.append(_ability_line(ability))
    if companion:
        var guard: String = unit.get("bodyguard", "")
        lines.append("Bodyguard (gold shield): %s" % (_unit_label(guard) + " takes half of each melee blow aimed at %s" % unit.name if not guard.is_empty() else "none — keep a stack beside %s" % unit.name))
    var notes: Array[String] = []
    if unit.get("mad", false):
        lines.append("[color=#%s][b]MAD[/b] this turn: takes no orders and attacks the nearest stack, friend or foe[/color]" % MAD.to_html(false))
    if unit.get("bitten", false):
        lines.append("[color=#%s][b]BITTEN[/b] (rabies): %s. %s.[/color]" % [MAD.to_html(false), BITE_RULE, CURE_RULE])
    if unit.get("reckless", false):
        lines.append("[color=#%s][b]Reckless[/b] · %s[/color]" % [CHARGE.to_html(false), RECKLESS_RULE])
    if "rabid" in unit.get("abilities", []):
        lines.append("[color=#%s]Rabid: 1 bite in 10 that lands infects the stack it hits[/color]" % MAD.to_html(false))
    notes.append("retaliation used this round" if unit.get("retaliated", false) else "will retaliate once this round")
    var acted := false
    for slot in state.get("initiative", []):
        if slot.key == unit.key: acted = slot.acted
    if acted: notes.append("has acted")
    lines.append("[color=#%s]%s[/color]" % [DIM.to_html(false), " · ".join(notes)])
    if int(unit.get("specialist_pct", 0)) > 0:
        lines.append("[color=#%s]Combo +%d%%[/color] against marked or rooted enemies. Melee also exploits daze or weakness. Shots exploit slow or poison." % [GOLD.to_html(false), int(unit.specialist_pct)])
    var names: Array[String] = []
    for ability in unit.get("abilities", []):
        if str(ability) != "companion": names.append(str(ability).replace("_", " "))   # said in the lines above
    if not names.is_empty(): lines.append("[color=#%s]Traits: %s[/color]" % [DIM.to_html(false), ", ".join(names)])
    _show_inspection("\n".join(lines))

## Whose a stack is, as the inspector says it.
func _owner_text(unit: Dictionary) -> String:
    if state.get("skirmish") != null: return _side_name(str(unit.get("side", "player" if unit.player else "enemy")))
    return "Your expedition" if unit.player else "Enemy"

## "+2 defence, +20% damage" from a status entry or (aura_* keys) a unit.
func _modifier_text(entry: Dictionary) -> String:
    var text := Board.modifier_text(entry)
    return text if not text.is_empty() else "in effect"

func _aura_text(unit: Dictionary) -> String:
    return Board.modifier_text({"attack": unit.get("aura_attack", 0), "defense": unit.get("aura_bonus", 0),
        "speed": unit.get("aura_speed", 0), "damage_pct": unit.get("aura_damage_pct", 0),
        "double_strike_pct": unit.get("aura_double_strike_pct", 0)})

## One inspector line for an ability of the stack:
## "Aura · Kindred Ward (friends within 2 hexes: +2 defence): Friends within ..."
func _ability_line(ability: Dictionary) -> String:
    var kind := str(ability.get("kind", "passive"))
    var tag := kind.capitalize()
    var title := str(ability.get("name", ability.get("id", "")))
    var colour := GOLD if kind != "active" else Board.OTHER_COLOR
    var numbers := ""
    if kind == "aura":
        # The engine's numbers at this level, in the colour its reach is outlined in.
        var aura: Dictionary = ability.get("aura", {}).duplicate()
        if int(aura.get("radius", 0)) <= 0: aura["radius"] = int(ability.get("radius", 0))
        if int(aura.radius) > 0:
            numbers = " (%s)" % Board.aura_gives(aura)
            colour = Board.AURA_COLORS.get(Board.aura_kind(aura), GOLD)
    if kind == "active":
        tag = "Ability"
        if not str(ability.get("attack", "")).is_empty():
            var cooldown := int(ability.get("cooldown", 0))
            tag = "Attack (%d-turn cooldown)" % cooldown if cooldown > 0 else "Attack (every turn)"
        if ability.get("encounter", false):
            tag = "Once per battle" + (" (used)" if ability.get("spent", false) else "")
            colour = DIM if ability.get("spent", false) else GOLD
        elif int(ability.get("cooldown_left", 0)) > 0: tag += " (ready in %d)" % int(ability.cooldown_left)
    return "[color=#%s]%s · [b]%s[/b]%s: %s[/color]" % [colour.to_html(false), tag, title, numbers, str(ability.get("description", ""))]

## The auras whose reach covers `cell`, for the status line: " · Inside Tarian's Kindred Ward (friends within 2 hexes: +2 defence)".
func _auras_at(cell: Array) -> String:
    if cell.is_empty(): return ""
    var parts: Array[String] = []
    for unit in state.get("units", []):
        if int(unit.count) <= 0 or unit.get("hidden", false): continue
        for area in Board.aura_areas(unit):
            if _hex_distance(unit.cell, cell) <= int(area.radius): parts.append("%s's %s (%s)" % [unit.name, area.name, area.gives])
    return (" · Inside " + ", ".join(parts)) if not parts.is_empty() else ""

# ── Abilities ─────────────────────────────────────────────────────────────────

## The active stack's ability `id` as the engine reports it now, or {}.
func _active_ability(id: String) -> Dictionary:
    for ability in state.get("active_abilities", []):
        if str(ability.get("id", "")) == id: return ability
    return {}

## The buttons now on screen, in key order (1, 2, 3).
func ability_buttons() -> Array:
    return _ability_box.get_children()

## One button per active ability of the stack whose turn it is; passive and aura
## abilities are in the inspector. Nothing here knows any ability by its id.
func _build_abilities() -> void:
    _ability_hover = ""
    for child in _ability_box.get_children():
        _ability_box.remove_child(child)
        child.queue_free()
    var ongoing: bool = state.get("result", "") == "ongoing"
    var list: Array = []
    if ongoing and _opening() == 0 and not _deploying() and not _stepping() and (not _arena or _human_turn()):
        for ability in state.get("active_abilities", []):
            if str(ability.get("kind", "")) == "active": list.append(ability)
    _ability_box.visible = not list.is_empty()
    var locked: bool = busy or auto_battle or not _human_turn() or _reckless_turn()
    if locked or not _active_ability(_ability_id).get("usable", false): _ability_id = ""
    if _ability_id.is_empty():
        _ability_step = ""
        _ability_target = []
    for index in list.size():
        var ability: Dictionary = list[index]
        var id := str(ability.id)
        var button := Board.WrapTipButton.new()   # its tooltip holds the whole description, wrapped
        button.name = "Ability_" + id
        button.set_meta("ability", id)
        button.custom_minimum_size = Vector2(0, 46)
        button.size_flags_horizontal = Control.SIZE_EXPAND_FILL
        button.clip_text = true
        button.add_theme_font_size_override("font_size", 13)
        _style_button(button, bool(ability.get("encounter", false)), true)
        var wait := int(ability.get("cooldown_left", 0))
        var second := "key %d" % (index + 1)
        if ability.get("encounter", false): second = "once a battle · %d" % (index + 1)
        if ability.get("army_item", false): second = "one per army · %d" % (index + 1)
        if ability.get("spent", false): second = "used"
        elif wait > 0: second = "ready in %d turn%s" % [wait, "" if wait == 1 else "s"]
        elif not ability.get("usable", false): second = "not now"
        button.text = ("Back · Esc" if not _ability_step.is_empty() else "Cancel · Esc") if id == _ability_id else "%s\n%s" % [str(ability.name), second]
        button.disabled = locked or not ability.get("usable", false)
        if _arena: _action_card(button, ability, index, list.size())
        button.tooltip_text = _ability_help(ability, true)
        button.pressed.connect(press_ability.bind(id))
        button.mouse_entered.connect(func():
            _ability_hover = id
            if _arena: _update_inspection()
            _update_status())
        button.mouse_exited.connect(func():
            if _ability_hover == id: _ability_hover = ""
            if _arena: _update_inspection()
            _update_status())
        _ability_box.add_child(button)
    board.ability_mode = not _ability_id.is_empty() or (_stepping() and _human_turn() and not busy and not auto_battle)
    board.ability_targets = _aim_cells() if not _ability_id.is_empty() else (_step_cells() if board.ability_mode else [])
    board.ability_anchor = _ability_target if not _ability_id.is_empty() else []
    board.step_keys = _step_keys() if board.ability_mode and _ability_id.is_empty() else []
    board.step_key = _step_key
    # Ability buttons share their row with Defend: it narrows beside them, and has the row to itself otherwise.
    defend.clip_text = true
    var frenzy: bool = state.get("blood_frenzy", false)
    defend.text = "Pass · D\nBlood Frenzy" if frenzy else ("Defend\nkey D" if _ability_box.visible else DEFEND_TEXT)
    defend.add_theme_font_size_override("font_size", 13 if _ability_box.visible else 16)
    defend.position = Vector2(1100, 458) if _ability_box.visible else Vector2(830, 458)
    defend.size = Vector2(130, 46) if _ability_box.visible else Vector2(400, 46)
    defend.tooltip_text = "Skip the extra strike. Passing grants no healing or defence." if frenzy else "Defend: +25% defence until this stack's next turn. Ends its turn."

## The hexes lit for the ability being aimed, at the step it is at: its targets, then
## (for the target chosen) the standing hexes of an attack or a slide's destinations.
func _aim_cells() -> Array:
    var ability := _active_ability(_ability_id)
    if ability.is_empty(): return []
    match _ability_step:
        "from": return _second_cells(ability, "strike_from", "from")
        "to": return _second_cells(ability, "slide", "to")
    return ability.get("targets", [])

## For the target chosen: an attack ability's standing hexes ("strike_from" / "from")
## or a slide's destinations ("slide" / "to").
func _second_cells(ability: Dictionary, list: String, key: String) -> Array:
    for entry in ability.get(list, []):
        if entry.target == _ability_target: return entry.get(key, [])
    return []

## A click on a lit hex while aiming: choose the target (and, if the ability needs a
## second hex, light those), or the second hex; then the ability is used.
func _aim_click(cell: Array) -> void:
    var ability := _active_ability(_ability_id)
    if not cell in _aim_cells():
        _log("%s cannot be used there: click one of the lit hexes, or press Esc to %s." % [str(ability.get("name", "That ability")), "go back" if not _ability_step.is_empty() else "cancel"], DIM)
        return
    var id := _ability_id
    if _ability_step == "from":
        use_ability_at(id, {"target": _ability_target, "from": cell})
        return
    if _ability_step == "to":
        use_ability_at(id, {"target": _ability_target, "to": cell})
        return
    _ability_target = cell
    var from := _second_cells(ability, "strike_from", "from")
    var to := _second_cells(ability, "slide", "to")
    if not to.is_empty():
        _ability_step = "to"
        _refresh()
    elif from.size() > 1:
        _ability_step = "from"
        _refresh()
    elif from.size() == 1: use_ability_at(id, {"target": cell, "from": from[0]})
    else: use_ability_at(id, {"target": cell})

## Esc while aiming: back from the second hex to the target, or put the ability down.
func cancel_aim() -> void:
    if not _ability_step.is_empty():
        _ability_step = ""
        _ability_target = []
    else: _ability_id = ""
    _refresh()

## "range 6, usable again after 2 turns, ends the turn"
func _ability_facts(ability: Dictionary) -> String:
    var facts: Array[String] = []
    if ability.get("encounter", false): facts.append("once per battle" + (" (already used)" if ability.get("spent", false) else ""))
    if int(ability.get("range", 0)) > 0: facts.append("range %d" % int(ability.range))
    if int(ability.get("cooldown", 0)) > 0: facts.append("usable again after %d turn%s" % [int(ability.cooldown), "" if int(ability.cooldown) == 1 else "s"])
    facts.append("ends the turn" if ability.get("ends_turn", true) else "does not end the turn")
    return ", ".join(facts)

## What an ability does, how far, how often, and (when it cannot be used) why.
func _ability_help(ability: Dictionary, lines := false) -> String:
    var parts: Array[String] = [str(ability.get("description", ""))]
    parts.append(_ability_facts(ability).capitalize() + ".")
    if not ability.get("usable", false):
        var reason := str(ability.get("reason", ""))
        parts.append("Cannot be used now: %s" % (reason if not reason.is_empty() else "it is not this stack's turn."))
    return ("\n" if lines else " ").join(parts)

## An ability button (or its number key): abilities that need no target fire at
## once; the others light their legal hexes and wait for a click on one.
func press_ability(id: String) -> bool:
    var ability := _active_ability(id)
    if ability.is_empty() or busy or auto_battle or not _human_turn() or _reckless_turn(): return false
    if not ability.get("usable", false):
        _log("%s cannot be used now: %s" % [str(ability.get("name", id)), str(ability.get("reason", ""))], FOE)
        return false
    if str(ability.get("targeting", "")) in ["self", "none"]:
        var targets: Array = ability.get("targets", [])
        return use_ability(id, Vector2i(targets[0][0], targets[0][1]) if not targets.is_empty() else Vector2i.ZERO)
    if _ability_id == id and not _ability_step.is_empty():
        cancel_aim()   # the button reads "Back" while the second hex is picked
        return true
    _ability_id = "" if _ability_id == id else id
    _ability_step = ""
    _ability_target = []
    _clear_route()
    _stand = {}
    _refresh()
    return true

## The active stack uses ability `id` on `cell` (the engine decides whether it may).
func use_ability(id: String, cell := Vector2i.ZERO) -> bool:
    return use_ability_at(id, {"target": [cell.x, cell.y]})

## The same with every hex it may need: {"target": [q, r], "from": [q, r], "to": [q, r]}
## (an attack ability's standing hex; a slide's destination).
func use_ability_at(id: String, where: Dictionary) -> bool:
    if busy or state.is_empty() or state.result != "ongoing": return false
    if _reckless_turn(): return _refuse_reckless()
    var raw: String
    if bridge.has_method("use_ability_at"): raw = bridge.use_ability_at(id, JSON.stringify(where), _order_side())
    else: raw = bridge.use_ability(id, int(where.target[0]), int(where.target[1]), _order_side())
    var reply := _decode_reply(raw)
    if not reply.get("ok", false):
        _log(str(reply.get("error", "That ability cannot be used there.")), FOE)
        return false
    _clear_route()
    _consume(reply)
    return true

# ── Free steps ────────────────────────────────────────────────────────────────

## Some stacks may take a free step now (Rally Blast, a Parting Shot): until they
## have, or Done is pressed, no other order is taken.
func _stepping() -> bool:
    return state.get("result", "") == "ongoing" and not state.get("free_steps", []).is_empty()

func _step_keys() -> Array:
    var out: Array = []
    for step in state.get("free_steps", []): out.append(str(step.unit))
    return out

func _step_entry(key: String) -> Dictionary:
    for step in state.get("free_steps", []):
        if str(step.unit) == key: return step
    return {}

## The hexes the chosen stack may step to (the first that may step, until one is chosen).
func _step_cells() -> Array:
    if not _step_key in _step_keys(): _step_key = "" if _step_keys().is_empty() else _step_keys()[0]
    return _step_entry(_step_key).get("targets", [])

## A click while stepping: a ringed stack is chosen; a lit hex takes the chosen stack's step.
func _step_click(cell: Array) -> void:
    var unit := _unit_at(cell)
    if not unit.is_empty() and unit.key in _step_keys():
        _step_key = unit.key
        _refresh()
        return
    if cell in _step_cells():
        free_step(_step_key, cell)
        return
    _log("Free steps: click a ringed stack to choose it, then a lit hex to step it there; Done (Enter) gives up the rest.", DIM)

## Stack `key` takes its free step to `cell`.
func free_step(key: String, cell: Array) -> bool:
    if busy or not units.has(key) or not _stepping(): return false
    if not bridge.has_method("free_step"):
        _log("This build cannot take a free step (UmmCombat.free_step is missing). Press Done to go on without it.", FOE)
        return false
    var from: Array = units[key].cell
    var reply := _decode_reply(bridge.free_step(int(cell[0]), int(cell[1]), int(from[0]), int(from[1]), _order_side()))
    if not reply.get("ok", false):
        _log(str(reply.get("error", "That stack cannot step there.")), FOE)
        return false
    _consume(reply)
    return true

## Done: the free steps not taken are given up.
func end_free_steps() -> bool:
    if not _stepping() or steps_done.disabled: return false
    var left := _step_keys().size()
    _log("Free steps done: %d stack%s did not step." % [left, "" if left == 1 else "s"], DIM)
    return issue("end_free_steps")

# ── Hotseat ───────────────────────────────────────────────────────────────────

func _build_handover() -> void:
    handover = Control.new()
    handover.name = "Handover"
    handover.size = size
    handover.mouse_filter = Control.MOUSE_FILTER_STOP
    handover.z_index = 60
    add_child(handover)
    _handover_shade = ColorRect.new()
    _handover_shade.name = "Shade"
    _handover_shade.size = size
    _handover_shade.color = Color("14110c")
    handover.add_child(_handover_shade)
    _handover_label = _label(Vector2(190, 250), Vector2(900, 180), 26)
    _handover_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
    _handover_label.reparent(handover)
    var ready := _button("Show my deployment · Enter", Vector2(440, 470), close_handover)
    ready.name = "Ready"
    ready.reparent(handover)
    handover.hide()

## Each deployment of a hotseat battle opens behind a cover, so the player who is
## not placing can look away first. (The engine also hides the other army.)
func _sync_hotseat() -> void:
    if not _hotseat(): return
    if state.get("result", "") == "ongoing":
        auto_battle = bool(state.get("auto", {}).get(_side(), false))
        auto_button.set_pressed_no_signal(auto_battle)
    if _deploying() and state.get("result", "") == "ongoing" and _handover_shown_for != _side():
        _handover_shown_for = _side()
        var other := "enemy" if _side() == "player" else "player"
        _handover_label.text = "%s places their army now.\n\n%s: look away until %s.\nNeither side sees the other's placement." % [
            _side_name(_side()).to_upper(), _side_name(other), "it is your turn to place" if _side() == "player" else "the battle starts"]
        handover.show()
    elif not _deploying(): handover.hide()

func close_handover() -> void:
    handover.hide()

func _auto_toggled(enabled: bool) -> void:
    if not _hotseat():
        auto_battle = enabled
        _refresh()
        _schedule_ai()
        return
    _auto_wish = 1 if enabled else 0
    if not busy: _apply_auto()

## Hotseat: auto-battle is the engine's flag for one side (set_auto), here the side whose turn it is.
func _apply_auto() -> void:
    if _auto_wish < 0 or state.get("result", "") != "ongoing": return
    var enabled := _auto_wish == 1
    _auto_wish = -1
    var reply := _decode_reply(bridge.set_auto(_side(), enabled))
    if not reply.get("ok", false):
        _log(str(reply.get("error", "Auto-battle could not be changed.")), FOE)
        return
    _set_state(reply.state)
    board.sync(state)
    _log("Auto-battle %s for %s." % ["on" if enabled else "off", _side_name(_side())], DIM)
    _sync_hotseat()
    _refresh()
    _schedule_ai()

# ── Hover forecast ────────────────────────────────────────────────────────────

func _cell_hovered(cell: Vector2i, inside: bool) -> void:
    _hover_cell = [cell.x, cell.y] if inside else []
    board.hover_cell = _hover_cell
    var unit := _unit_at(_hover_cell)
    _hover_key = unit.key if not unit.is_empty() else ""
    _stand = _pick_stand()
    _update_inspection()
    _update_status()

func _pointer_moved(point: Vector2) -> void:
    _pointer = point
    if board.hover_kind == "attack" and _hover_options().size() > 1:
        var before := _stand
        _stand = _pick_stand()
        if _stand != before: _update_status()

# ── Routes (waypoints) ────────────────────────────────────────────────────────

func _occupied() -> Dictionary:
    var taken := {}
    for work in state.get("obstacles", state.get("fieldworks", [])): taken[Vector2i(work.cell[0], work.cell[1])] = true
    for unit in state.get("units", []):
        if int(unit.count) > 0 and unit.key != state.get("active", ""): taken[Vector2i(unit.cell[0], unit.cell[1])] = true
    return taken

func _neighbours(cell: Vector2i) -> Array:
    var out := []
    for d in [Vector2i(1, 0), Vector2i(1, -1), Vector2i(0, -1), Vector2i(-1, 0), Vector2i(-1, 1), Vector2i(0, 1)]:
        var n: Vector2i = cell + d
        var col := n.x
        var row := n.y + (col - (col & 1)) / 2
        if col >= 0 and col < int(state.get("width", 11)) and row >= 0 and row < int(state.get("height", 5)): out.append(n)
    return out

## Shortest free path from `from` to `to` (cells after `from`), avoiding
## stacks and the hexes in `used`; [] when there is none.
func _segment(from: Vector2i, to: Vector2i, used: Dictionary) -> Array:
    if from == to: return []
    var blocked := _occupied()
    var previous := {from: from}
    var queue: Array[Vector2i] = [from]
    while not queue.is_empty():
        var current: Vector2i = queue.pop_front()
        if current == to: break
        for next in _neighbours(current):
            if previous.has(next) or blocked.has(next) or used.has(next): continue
            previous[next] = current
            queue.append(next)
    if not previous.has(to): return []
    var path := []
    var cell := to
    while cell != from:
        path.push_front([cell.x, cell.y])
        cell = previous[cell]
    return path

## The route through the waypoints to `dest` (cells after the active hex),
## or [] if it cannot be walked; its length may exceed the move range.
func _route_to(dest: Array) -> Array:
    var active: Dictionary = units.get(state.get("active", ""), {})
    if active.is_empty(): return []
    var at := Vector2i(active.cell[0], active.cell[1])
    var used := {at: true}
    var route := []
    for stop in waypoints + [dest]:
        var target := Vector2i(stop[0], stop[1])
        if target == at: continue
        var leg := _segment(at, target, used)
        if leg.is_empty(): return []
        for cell in leg: used[Vector2i(cell[0], cell[1])] = true
        route.append_array(leg)
        at = target
    return route

func _move_range() -> int:
    return int(units.get(state.get("active", ""), {}).get("move", 0))

## Hexes still reachable after walking through the waypoints.
func _route_reach() -> Array:
    if waypoints.is_empty(): return []
    var so_far := _route_to(waypoints[-1])
    var left := _move_range() - so_far.size()
    var used := {}
    var active: Dictionary = units.get(state.get("active", ""), {})
    used[Vector2i(active.cell[0], active.cell[1])] = true
    for cell in so_far: used[Vector2i(cell[0], cell[1])] = true
    var blocked := _occupied()
    var out := []
    var frontier: Array = [Vector2i(waypoints[-1][0], waypoints[-1][1])]
    for step in left:
        var next_frontier := []
        for cell in frontier:
            for n in _neighbours(cell):
                if used.has(n) or blocked.has(n): continue
                used[n] = true
                out.append([n.x, n.y])
                next_frontier.append(n)
        frontier = next_frontier
    return out

func _clear_route() -> void:
    waypoints.clear()
    board.waypoints = waypoints
    board.route_reach = []

## Ctrl/Shift+click: add a waypoint (or drop it and those after it if clicked again).
func _toggle_waypoint(cell: Array) -> void:
    var index := waypoints.find(cell)
    if index >= 0:
        waypoints = waypoints.slice(0, index)
    else:
        if not _unit_at(cell).is_empty(): return
        var route := _route_to(cell)
        if route.is_empty() or route.size() > _move_range():
            _log("That waypoint is out of reach.", FOE)
            return
        waypoints.append(cell)
    board.waypoints = waypoints
    board.route_reach = _route_reach()
    _stand = _pick_stand()
    _update_status()

## Options (standing hexes) for attacking the hovered enemy; empty if none.
## With waypoints, only standing hexes the route can reach, carrying that route.
func _hover_options() -> Array:
    var unit := _unit_at(_hover_cell)
    if unit.is_empty():
        # An obstacle: each option carries the preview's "ranged" (a shot from where it stands).
        var preview := _obstacle_preview(_hover_cell)
        var out := []
        for option in preview.get("options", []):
            var copy: Dictionary = option.duplicate()
            copy["ranged"] = preview.ranged
            if not waypoints.is_empty():
                if preview.ranged: continue
                var route := _route_to(option.from)
                if route.is_empty() or route.size() > _move_range(): continue
                copy.path = route
            out.append(copy)
        return out
    for preview in state.get("previews", []):
        if preview.key != unit.key: continue
        if waypoints.is_empty(): return preview.get("options", [])
        var routed := []
        for option in preview.get("options", []):
            if option.get("ranged", false): continue
            var route := _route_to(option.from)
            if route.is_empty() or route.size() > _move_range(): continue
            var copy: Dictionary = option.duplicate()
            copy.path = route
            routed.append(copy)
        return routed
    return []

## HoMM3 sword cursor: the standing hex is the target's neighbour on the side
## the pointer sits on; if that side is not legal, the closest legal side.
func _pick_stand() -> Dictionary:
    var options := _hover_options()
    if options.is_empty(): return {}
    if options.size() == 1: return options[0]
    var centre := Board.cell_point(_hover_cell)
    var toward := _pointer - centre
    var best: Dictionary = options[0]
    var best_score := -INF
    for option in options:
        var side := Board.cell_point(option.from) - centre
        var score := toward.normalized().dot(side.normalized()) if toward.length() > 3.0 else -side.length()
        if score > best_score:
            best_score = score
            best = option
    if toward.length() <= 3.0:
        # Pointer dead centre: use the engine's own pick (pin first, then shortest walk).
        for preview in state.get("previews", []) + state.get("obstacle_previews", []):
            if preview.cell == _hover_cell:
                for option in options:
                    if option.from == preview.get("best", []): best = option
    return best

func _unit_at(cell: Array) -> Dictionary:
    if cell.is_empty(): return {}
    for unit in state.get("units", []):
        if unit.cell == cell and int(unit.count) > 0 and not unit.get("hidden", false): return unit
    return {}

func _range_text(low: int, high: int) -> String:
    return str(low) if low == high else "%d–%d" % [low, high]

func _update_status() -> void:
    board.footprint = []
    board.scatter_preview = {}
    var text := ""
    var brief := ""   # a shorter wording for the status line, when `text` is too long for it
    var kind := ""
    var label := ""
    var ongoing: bool = state.get("result", "") == "ongoing"
    var my_turn: bool = ongoing and not busy and not auto_battle and _human_turn() and not _deploying() and _opening() == 0 and not _reckless_turn()
    var deploy_ui: bool = ongoing and not busy and not auto_battle and _deploying()
    var unit := _unit_at(_hover_cell)
    var active: Dictionary = units.get(state.get("active", ""), {})
    if not ongoing:
        text = "The battle is over."
    elif _deploying():
        var deployed := _deploy_hover(unit)
        text = deployed[0]
        kind = deployed[1]
    elif _opening() > 0:
        var chosen: Array[String] = []
        for key in _orders: chosen.append(_unit_name(key))
        text = "[b]TACTICS[/b]: click up to %d stack%s to act first · %s · Enter" % [
            _opening(), "" if _opening() == 1 else "s", (" → ".join(chosen)) if not chosen.is_empty() else "none: usual order"]
    elif not my_turn:
        if state.get("mad_turn", false) and not busy: text = "[color=#%s]%s is mad (rabid bite): it attacks the nearest stack, friend or foe.[/color]" % [MAD.to_html(false), _unit_label(state.get("active", ""))]
        elif _reckless_turn() and not busy: text = "[color=#%s]%s charges on his own: he picks his own fight and takes no orders.[/color]" % [CHARGE.to_html(false), _unit_name(state.get("active", ""))]
        elif auto_battle: text = "Auto-battle: the AI commands your stacks. Untick Auto-battle to take over."
        elif busy: text = "Resolving…"
        else: text = "Enemy turn — %s is deciding." % _unit_label(state.get("active", ""))
        if not unit.is_empty(): text = "%s (%s) — right-click to keep its details on screen." % [_unit_label(unit.key), "yours" if _mine(unit) else "enemy"]
        text += _zones_at_text(_hover_cell)
    elif _stepping():
        var mover := _unit_label(_step_key) if units.has(_step_key) else "a stack"
        var far := int(_step_entry(_step_key).get("distance", 0))
        text = "[b]FREE STEPS[/b] · %d stack%s may step · %s: click a lit hex (up to %d hex%s) · click another ringed stack to choose it · Done (Enter) ends them" % [
            _step_keys().size(), "" if _step_keys().size() == 1 else "s", mover, far, "" if far == 1 else "es"]
        if _hover_cell in _step_cells():
            kind = "move"
            text = "Step %s here (a free step: no shots or strikes answer it)%s" % [mover, _zones_text(_hover_cell, units.get(_step_key, {}))]
        elif not unit.is_empty() and unit.key in _step_keys(): kind = "move"
        else: kind = "blocked"
    elif not _ability_id.is_empty():
        var aimed := _active_ability(_ability_id)
        kind = "attack" if _hover_cell in _aim_cells() else "blocked"
        label = str(aimed.get("name", "")) if kind == "attack" else ""
        var aim := "[b]%s[/b] · %s · Esc cancels" % [str(aimed.get("name", "")).to_upper(), _aim_hint(aimed)]
        if not _ability_step.is_empty(): aim = "[b]%s[/b] on %s · %s · Esc goes back" % [str(aimed.get("name", "")).to_upper(), _unit_label(str(_unit_at(_ability_target).get("key", ""))), _aim_hint(aimed)]
        text = "%s · %s" % [aim, str(aimed.get("description", ""))]
        # A long description stays whole in the button's tooltip and in the acting stack's panel.
        brief = "%s · %s · what it does: point at its button" % [aim, _ability_facts(aimed)]
        if _arena:
            text = aim
            brief = aim
            for pattern in aimed.get("footprints", []):
                if pattern.target == _hover_cell:
                    label = ""  # Leave the affected units visible.
                    board.footprint = pattern.cells
                    text += " · %d hexes in gold" % board.footprint.size()
                    if aimed.id == "venom_gas":
                        var exposed_allies := 0
                        for cell in board.footprint:
                            var stack := _unit_at(cell)
                            if not stack.is_empty() and _mine(stack): exposed_allies += 1
                        text = "[b]Venom Gas[/b] · ALL at turn start · %d damage + weakened · poison 5 × 3" % int(aimed.all_start_damage)
                        if exposed_allies: text += " · [color=#ff967f]Allies at risk: %d[/color]" % exposed_allies
                        brief = text
                    break
        for pattern in aimed.get("scatter", []):
            if pattern.target != _hover_cell: continue
            board.scatter_preview = pattern
            var friends := 0
            for risk in pattern.cells:
                var exposed := _unit_at(risk.cell)
                if not exposed.is_empty() and _mine(exposed): friends += 1
            label = ""   # keep the probability plates clear
            var drift := roundi(100.0 * (pattern.faces - pattern.aim_weight) / pattern.faces)
            var odds := "%d%% scatter" % drift if drift else "Precise"
            text = "[b]%s[/b] · %s · %d impact / %d splash" % [aimed.name, odds, int(pattern.damage), int(pattern.splash)]
            if aimed.has("all_start_damage"):
                text += " · Cloud deals %d to ALL at turn start" % int(aimed.all_start_damage)
            else: text += " · numbers show hit chance"
            if friends > 0: text += " · [color=#ff967f]Allies at risk: %d[/color]" % friends
            if pattern.miss > 0: text += " · %d%% lost" % roundi(100.0 * pattern.miss / pattern.faces)
            brief = text
            break
        if kind == "attack" and aimed.has("impacts"):
            var victim_cell: Array = _ability_target if _ability_step == "from" else _hover_cell
            var angles: Array = []
            for option in aimed.impacts:
                if option.target != victim_cell: continue
                if _ability_step == "from" and option.from != _hover_cell: continue
                angles.append(option)
            if angles.size() == 1:
                var hit: Dictionary = angles[0]
                var bonus := int(hit.collision_pct)
                label = "Impact +%d%%" % bonus if bonus > 0 else "Push %d" % int(hit.steps)
                var push_text := "no push"
                if int(hit.steps) == 1: push_text = "push 1 hex on survival"
                elif int(hit.steps) > 1: push_text = "push %d hexes on survival" % int(hit.steps)
                text = "[b]%s[/b] · %s damage · %s" % [label, _range_text(int(hit.damage_min), int(hit.damage_max)), push_text]
                if hit.pinned: text += " · pinned"
                text += " · can retaliate" if hit.retaliation else " · no retaliation"
                brief = text
            elif angles.size() > 1:
                text = "Choose this enemy, then point at a striking hex to compare damage and push distance."
                brief = text
        if kind == "attack" and _ability_step == "to":
            var landing := _zones_text(_hover_cell, _unit_at(_ability_target))
            if not landing.is_empty():
                text = aim + landing
                brief = text
                label = "into " + str(_zones_against(_hover_cell, _unit_at(_ability_target))[0].get("ability_name", "the zone"))
    elif _hover_cell.is_empty():
        var how := "shoot" if active.get("ranged", false) and int(active.get("shots", 0)) > 0 and not active.get("engaged", false) else "strike"
        text = "%s: click enemy = %s · green hex = move · [b]Ctrl+click green = waypoint[/b] · D = defend" % [_unit_name(state.active), how]
        if _hotseat(): text = "%s · %s: enemy = %s · green hex = move · [b]Ctrl+click = waypoint[/b] · D = defend" % [_side_name(_side()).to_upper(), _unit_name(state.active), how]
        if state.get("blood_frenzy", false):
            text = "[b]Blood Frenzy[/b] · Choose an enemy for one more strike or press D to pass."
        if not waypoints.is_empty():
            text = "Route: %d waypoint%s · click green hex or enemy to go · Esc clears" % [waypoints.size(), "" if waypoints.size() == 1 else "s"]

    elif not unit.is_empty() and not _mine(unit):
        var preview := {}
        for candidate in state.get("previews", []):
            if candidate.key == unit.key: preview = candidate
        if not _stand.is_empty() and _stand_matches(preview): preview = _stand
        if not waypoints.is_empty() and not preview.is_empty() and _hover_options().is_empty() and not preview.ranged:
            kind = "blocked"
            text = "[color=#%s]Your route cannot reach a side of %s this turn[/color] — move a waypoint, or clear the route (Esc)." % [FOE.to_html(false), _unit_label(unit.key)]
        elif preview.is_empty():
            kind = "blocked"
            text = "[color=#%s]%s is out of reach this turn[/color] — %s can walk %d hexes and then strike an adjacent enemy." % [FOE.to_html(false), _unit_label(unit.key), _unit_name(state.active), active.get("move", 0)]
        else:
            kind = "attack"
            var damage := _range_text(int(preview.damage_min), int(preview.damage_max))
            var kills := _range_text(int(preview.kills_min), int(preview.kills_max))
            var verb := "Shoot" if preview.ranged else ("Walk up and attack" if not preview.get("path", []).is_empty() else "Attack")
            text = "[b]%s %s[/b]: %s damage, kills %s of %d" % [verb, _unit_label(unit.key), damage, kills, unit.count]
            label = "%s dmg · %s slain" % [damage, kills]
            if unit.get("companion", false):
                # One figure: the blow against its health, and whether it can fall to it.
                var fate := "it falls" if int(preview.kills_min) >= 1 else ("it may fall" if int(preview.kills_max) >= 1 else "")
                text = "[b]%s %s[/b]: %s damage of its %d health%s" % [verb, _unit_label(unit.key), damage, int(unit.hp), (" — " + fate) if not fate.is_empty() else ""]
                label = "%s dmg · %s" % [damage, fate if not fate.is_empty() else "of %d health" % int(unit.hp)]
            if int(preview.get("double_strike_pct", 0)) > 0:
                var follow_up := "%d%% second strike if both survive" % int(preview.double_strike_pct)
                text += " · " + follow_up
                label += " · " + follow_up
            var incoming: Array = preview.get("reactions", [])
            if not incoming.is_empty():
                text = _reaction_text(incoming).trim_prefix(" · ") + " · " + text
                label = "⚠ volley first · " + label
            if unit.get("defending", false):
                text += " · [color=#%s]it is defending (+25%% defence)[/color]" % FRIEND.to_html(false)
                label += " · defending"
            if int(preview.get("combo_pct", 0)) > 0:
                var combo := "COMBO +%d%%" % int(preview.combo_pct)
                text += " · [color=#%s]%s[/color]" % [GOLD.to_html(false), combo]
                label = combo + "  ·  " + label
            if preview.pinned:
                text += " · [color=#%s]PINNED: +50%%, no retaliation[/color]" % GOLD.to_html(false)
                label = "PINNED +50%  ·  " + label
            elif not preview.ranged and _pin_spots().size() > 0:
                text += " · [color=#%s]orange-marked sides would PIN it (+50%%)[/color]" % GOLD.to_html(false)
            if preview.get("guarded", false):
                text += " · [color=#%s]a bodyguard takes %s of the blow[/color]" % [GOLD.to_html(false), _range_text(int(preview.guard_min), int(preview.guard_max))]
                label += " · shielded"
            if preview.ranged and int(preview.get("range_pct", 100)) < 100:
                var penalty := "−%d%% at range" % (100 - int(preview.range_pct))
                text += " · " + penalty
                label += " · " + penalty
            if preview.ranged and preview.get("blocked", false):
                text += " · [color=#%s]BLOCKED SHOT: half damage[/color] (a stack is in the line of fire)" % FOE.to_html(false)
                label += " · blocked ½"
            elif preview.ranged: text += " · clear line of sight: full damage, no retaliation"
            elif preview.retaliation:
                var toll := "kills %s" % _range_text(int(preview.retaliation_kills_min), int(preview.retaliation_kills_max))
                if active.get("companion", false): toll = "of %s's %d health" % [active.name, int(active.hp)]
                text += " · [color=#%s]they strike back for %s (%s)[/color]" % [FOE.to_html(false), _range_text(int(preview.retaliation_min), int(preview.retaliation_max)), toll]
            elif int(preview.kills_min) >= int(unit.count): text += "" if unit.get("companion", false) else " · wipes out the stack"
            elif unit.get("retaliated", false): text += " · no retaliation: already used this round"
            else: text += " · no retaliation"
    elif not _obstacle_at(_hover_cell).is_empty():
        var piece := _obstacle_at(_hover_cell)
        var piece_name := str(piece.kind).replace("_", " ")
        var health := "%d / %d hp" % [int(piece.hp), int(piece.max_hp)] if int(piece.get("max_hp", 0)) > 0 else "cannot be broken"
        var sight := "blocks movement and arrows" if piece.get("opaque", true) else "blocks movement; arrows pass over it"
        var preview := _obstacle_preview(_hover_cell)
        if not _stand.is_empty() and _stand_matches(preview): preview = _merge_stand(preview)
        if preview.is_empty():
            kind = "blocked"
            text = "%s (%s): %s · out of reach — stand next to it, or shoot it with a clear line" % [piece_name.capitalize(), health, sight]
        else:
            kind = "attack"
            var damage := _range_text(int(preview.damage_min), int(preview.damage_max))
            var verb := "Shoot" if preview.ranged else ("Walk up and hack at" if not preview.get("path", []).is_empty() else "Hack at")
            var fells: bool = int(preview.damage_min) >= int(piece.hp)
            text = "[b]%s the %s[/b] (%s): %s damage%s · no strike back%s" % [verb, piece_name, health, damage, " — fells it, opens the hex" if fells else "", " · uses a shot" if preview.ranged else ""]
            label = "%s dmg · %s" % [damage, "fells it" if fells else "%d hp" % int(piece.hp)]
            if int(preview.get("double_strike_pct", 0)) > 0:
                var follow_up := "%d%% second strike if both survive" % int(preview.double_strike_pct)
                text += " · " + follow_up
                label += " · " + follow_up
            var incoming: Array = preview.get("reactions", [])
            if not incoming.is_empty():
                text = _reaction_text(incoming).trim_prefix(" · ") + " · " + text
                label = "⚠ volley first · " + label
    elif not unit.is_empty():
        text = "%s — %s." % [_unit_label(unit.key), "acting now" if unit.key == state.active else "your stack; right-click for details"]
    elif (_hover_cell in state.get("reachable", [])) if waypoints.is_empty() else (_hover_cell in board.route_reach or _hover_cell == waypoints[-1]):
        kind = "move"
        text = "Move here without attacking — this ends %s's turn." % _unit_name(state.active)
        if not waypoints.is_empty():
            text = "Move along your route (%d of %d hexes, %d waypoint%s) — this ends %s's turn." % [_route_to(_hover_cell).size(), _move_range(), waypoints.size(), "" if waypoints.size() == 1 else "s", _unit_name(state.active)]
        var volley := _reactions_at(_hover_cell)
        if not volley.is_empty(): text = _reaction_text(volley).trim_prefix(" · ") + " · " + text
        var near: Array[String] = []
        for other in state.get("units", []):
            if not _mine(other) and int(other.count) > 0 and not (other.ranged and int(other.shots) > 0) \
                    and _hex_distance(other.cell, _hover_cell) - 1 <= int(other.move):
                near.append(_unit_label(other.key))
        if not near.is_empty():
            text += " [color=#%s]In reach of %s: they can walk up and strike first.[/color]" % [FOE.to_html(false), ", ".join(near)]
        text = _zones_text(_hover_cell, active).trim_prefix(" · ") + " · " + text if not _zones_text(_hover_cell, active).is_empty() else text
        text += _auras_at(_hover_cell) + _zones_at_text(_hover_cell)
    else:
        kind = "blocked"
        text = "Out of reach — %s moves up to %d hexes, and cannot pass through stacks.%s%s" % [_unit_name(state.active), active.get("move", 0), _auras_at(_hover_cell), _zones_at_text(_hover_cell)]
    if _defend_hover and my_turn: text = _defend_explanation(active)
    if not _ability_hover.is_empty() and ongoing and not _active_ability(_ability_hover).is_empty():
        var pointed := _active_ability(_ability_hover)
        text = "[b]%s[/b]: %s" % [str(pointed.get("name", "")), _ability_help(pointed)]
        brief = "[b]%s[/b] · %s · what it does: this button's tooltip" % [str(pointed.get("name", "")), _ability_facts(pointed)]
        if _arena and pointed.usable:
            var prompt := "Click to apply immediately" if pointed.targeting in ["none", "self"] else "Click to select a target"
            if pointed.id == _ability_id: prompt = "Click to go back" if not _ability_step.is_empty() else "Click to cancel"
            text = "[b]%s[/b] · %s · %s" % [pointed.name, prompt, _ability_facts(pointed)]
        if not pointed.get("usable", false):
            # A shut button: why comes first; the description follows only if there is room for all of it.
            var reason := str(pointed.get("reason", ""))
            brief = "[b]%s[/b] [color=#%s]cannot be used now: %s[/color]" % [str(pointed.get("name", "")), FOE.to_html(false),
                reason if not reason.is_empty() else "it is not this stack's turn."]
            text = "%s · %s" % [brief, str(pointed.get("description", ""))]
    _show_status(text, brief)
    _show_warning(_companion_warnings() if ongoing else [])
    var walking: bool = my_turn and kind == "attack" and not _stand.is_empty() and _stand_matches_cell()
    board.stand_cell = _stand.from if walking and not _stand.path.is_empty() else []
    board.walk_path = _stand.path if walking else []
    board.move_path = _route_to(_hover_cell) if my_turn and kind == "move" else []
    board.pin_spots = _pin_spots() if my_turn and kind == "attack" else []
    board.reaction_lines = []
    if my_turn and kind in ["move", "attack"]:
        var dest: Array = _hover_cell if kind == "move" else (_stand.get("from", []) as Array)
        var shots: Array = _reactions_at(dest) if kind == "move" else _stand.get("reactions", [])
        for shot in shots:
            if units.has(shot.key): board.reaction_lines.append([units[shot.key].cell, dest, shot.blocked])
    board.pin_stand = []
    board.pin_ally = []
    if my_turn and kind == "attack" and not _stand.is_empty() and _stand.get("pinned", false):
        # The ally on the far side: the hex mirrored through the target.
        var mirror := [2 * int(_hover_cell[0]) - int(_stand.from[0]), 2 * int(_hover_cell[1]) - int(_stand.from[1])]
        var ally := _unit_at(mirror)
        if not ally.is_empty() and _mine(ally):
            board.pin_stand = _stand.from
            board.pin_ally = mirror
    board.shot_line = []
    if my_turn and kind == "attack" and not _stand.is_empty() and _stand.get("ranged", false):
        board.shot_line = [active.cell, _hover_cell]
        board.shot_blocked = _stand.get("blocked", false)
    if not _ability_id.is_empty():
        board.pin_spots = []
        board.pin_stand = []
        board.pin_ally = []
        board.reaction_lines = []
        board.shot_line = []
        board.walk_path = []
        board.stand_cell = []
    if deploy_ui: board.shot_line = []
    board.set_hover(kind if my_turn or deploy_ui else "", label if my_turn else "")

## What to click for the ability being aimed, at its step.
func _aim_hint(ability: Dictionary) -> String:
    if _arena:
        if ability.id != _ability_id: return "Select this power to highlight valid targets"
        if _ability_step == "from": return "Choose where to strike from"
        if _ability_step == "to": return "Choose the landing hex"
        if not ability.get("slide", []).is_empty(): return "Choose a stack, then its destination"
        if not ability.get("footprints", []).is_empty(): return "Point to preview, click to place"
        match str(ability.targeting):
            "enemy": return "Choose a highlighted enemy"
            "friend": return "Choose a highlighted ally"
            "obstacle": return "Choose an obstacle"
        return "Choose a highlighted hex"
    match _ability_step:
        "from": return "click a lit hex to strike from"
        "to": return "click a lit hex to put it there"
    if not ability.get("slide", []).is_empty(): return "click a lit hex: the stack to move, then where it goes"
    match str(ability.get("attack", "")):
        "strike": return "click a lit hex: the enemy to strike%s" % (" (then where to stand, if there is a choice)" if ability.get("strike_from", []).any(func(entry): return entry.get("from", []).size() > 1) else "")
        "shot": return "click a lit hex: the enemy to shoot"
    match str(ability.get("targeting", "")):
        "enemy": return "click a lit hex (an enemy)"
        "friend": return "click a lit hex (a friend)"
        "obstacle": return "click a lit hex (an obstacle)"
    return "click a lit hex to use it"

func _resisted(amount: int, unit: Dictionary) -> int:
    return roundi(amount * (100 - int(unit.get("resistance", 0))) / 100.0)

func _zone_damage(zone: Dictionary, unit: Dictionary) -> int:
    if zone.kind in ["fire", "venom_gas", "death_cloud"]:
        return _resisted(int(zone.damage), unit)
    return int(zone.damage)

## The zones on `cell` that would set off for `unit` (zones hurt the other side's stacks).
func _zones_against(cell: Array, unit: Dictionary) -> Array:
    var out: Array = []
    if unit.is_empty(): return out
    var side := str(unit.get("side", "player" if unit.get("player", false) else "enemy"))
    for zone in board.zones_at(cell):
        if zone.get("affects_all", false) or str(zone.get("side", "")) != side: out.append(zone)
    return out

## " · into Fire Pots: 6 damage, then weakened (deals half damage)" for `unit` landing on `cell`, "" when nothing waits there.
func _zones_text(cell: Array, unit: Dictionary) -> String:
    var parts: Array[String] = []
    for zone in _zones_against(cell, unit):
        var does: Array[String] = []
        if int(zone.get("damage", 0)) > 0: does.append("%d damage" % _zone_damage(zone, unit))
        for name in zone.get("conditions", []): does.append("%s (%s)" % [str(name), _condition_rule(str(name))])
        if zone.get("on_enter", false) or not zone.get("on_start", false):
            parts.append("into %s: %s" % [str(zone.get("ability_name", zone.get("kind", "a zone"))), ", then ".join(does) if not does.is_empty() else "it sets it off"])
        else: parts.append("onto %s: %s if it starts its turn there" % [str(zone.get("ability_name", zone.get("kind", "a zone"))), ", then ".join(does) if not does.is_empty() else "it sets it off"])
    if parts.is_empty(): return ""
    var colour := (FRIEND if not _mine(unit) else FOE).to_html(false)
    return " · [color=#%s]%s[/color]" % [colour, "; ".join(parts)]

## " · Fire Pots (the Warden's, yours; this round and 2 more): enemies entering or starting their turn there take 6 damage" for every zone on `cell`.
func _zones_at_text(cell: Array) -> String:
    var parts: Array[String] = []
    for zone in board.zones_at(cell):
        var whose := "yours" if str(zone.get("side", "")) == _side() else ("the enemy's" if not _hotseat() else _side_name(str(zone.get("side", ""))))
        var owner := str(zone.get("owner", ""))
        if units.has(owner): whose = "%s's, %s" % [_unit_name(owner), whose]
        var rounds := int(zone.get("rounds_left", 0))
        parts.append("%s (%s; this round%s): %s" % [str(zone.get("ability_name", zone.get("kind", "a zone"))), whose,
            (" and %d more" % rounds) if rounds > 0 else " only", _zone_effect(zone)])
    return (" · " + " · ".join(parts)) if not parts.is_empty() else ""

## Standing hexes (of those legal for this hover) that would pin the target.
func _pin_spots() -> Array:
    var out := []
    for option in _hover_options():
        if option.get("pinned", false): out.append(option.from)
    return out

func _stand_matches(preview: Dictionary) -> bool:
    for option in preview.get("options", []):
        if option.from == _stand.get("from", []): return true
    return false

## The engine's forecast for breaking the obstacle on `cell` this turn, or {}.
func _obstacle_preview(cell: Array) -> Dictionary:
    if cell.is_empty(): return {}
    for preview in state.get("obstacle_previews", []):
        if preview.cell == cell: return preview
    return {}

## An obstacle preview with the chosen standing hex's walk and reactions.
func _merge_stand(preview: Dictionary) -> Dictionary:
    var merged := preview.duplicate()
    merged.path = _stand.get("path", [])
    merged.reactions = _stand.get("reactions", [])
    return merged

func _stand_matches_cell() -> bool:
    for preview in state.get("previews", []) + state.get("obstacle_previews", []):
        if preview.cell == _hover_cell: return _stand_matches(preview)
    return false

## Mirrors CombatEngine::damageMultiplier (without armour bypass).
static func _damage_multiplier(attack: int, defence: int) -> float:
    var diff := attack - defence
    if diff >= 0: return 1.0 + 0.05 * mini(diff, 20)
    return maxf(0.3, 1.0 + 0.025 * diff)

## What Defend would do for `unit`, in numbers, against the hardest-hitting enemy.
## Enemy shooters that would fire as the active stack walks to `cell`.
func _reactions_at(cell: Array) -> Array:
    for entry in state.get("reaction_fire", []):
        if entry.cell[0] == cell[0] and entry.cell[1] == cell[1]: return entry.shots
    return []

## " · ⚠ Brigand ×8 fires as you close in: 12–20" for a list of reaction shots.
func _reaction_text(shots: Array) -> String:
    if shots.is_empty(): return ""
    var parts: Array[String] = []
    var low := 0
    var high := 0
    var blows: Array[String] = []   # guardians striking a stack that steps out of reach
    for shot in shots:
        if shot.get("opportunity", false):
            blows.append("%s strikes as you step away: %s" % [_unit_label(shot.key), _range_text(int(shot.damage_min), int(shot.damage_max))])
            continue
        parts.append(_unit_label(shot.key) + (" (blocked ½)" if shot.blocked else ""))
        low += int(shot.damage_min)
        high += int(shot.damage_max)
    var text := ""
    if not blows.is_empty(): text += " · [color=#%s]⚠ %s[/color]" % [FOE.to_html(false), " · ".join(blows)]
    if not parts.is_empty():
        text += " · [color=#%s]⚠ %s fire%s as you close in: %s damage first[/color]" % [FOE.to_html(false), ", ".join(parts), "" if parts.size() > 1 else "s", _range_text(low, high)]
    return text

func _defend_explanation(unit: Dictionary) -> String:
    if state.get("blood_frenzy", false): return "Pass on the extra strike. No healing or defence bonus."
    var defence := int(unit.get("defense", 0))
    var braced := defence + defence / 4
    var worst := {}
    for other in state.get("units", []):
        if not _mine(other) and int(other.count) > 0 and (worst.is_empty() or int(other.attack) > int(worst.attack)): worst = other
    var less := ""
    if not worst.is_empty():
        var before := _damage_multiplier(int(worst.attack), defence)
        var after := _damage_multiplier(int(worst.attack), braced)
        less = " · ~%d%% less damage from %s" % [roundi(100.0 * (1.0 - after / before)), _unit_name(worst.key)]
    return "[b]Defend[/b]: defence %d → %d%s · lasts until its next turn · retaliation stays ready" % [defence, braced, less]

static func _hex_distance(a: Array, b: Array) -> int:
    var dq: int = int(a[0]) - int(b[0])
    var dr: int = int(a[1]) - int(b[1])
    return (absi(dq) + absi(dr) + absi(dq + dr)) / 2

# ── Input ─────────────────────────────────────────────────────────────────────

## Tactics rank still to use: how many of your stacks you may order to act first.
func _deploying() -> bool:
    return bool(state.get("deploying", false))

func _opening() -> int:
    return int(state.get("opening", 0))

func _refresh_order_choices() -> void:
    for child in _orders_list.get_children():
        _orders_list.remove_child(child)
        child.queue_free()
    if not _orders_scroll.visible: return
    for unit in state.get("units", []):
        if not unit.player or int(unit.count) <= 0: continue
        var button := Button.new()
        button.name = unit.key
        var selected := _orders.find(unit.key)
        button.text = ("%d. SELECTED · " % (selected + 1) if selected >= 0 else "Choose starter · ") + "%s ×%d    |    Speed %d + roll %d = %d" % [unit.name, int(unit.count), int(unit.speed), int(unit.get("initiative_roll", 0)), int(unit.get("initiative_score", unit.speed))]
        button.icon = Board.unit_texture(unit.id)
        button.expand_icon = true
        button.add_theme_constant_override("icon_max_width", 42)
        button.add_theme_font_size_override("font_size", 18)
        button.tooltip_text = "Click again to remove this order." if selected >= 0 else "Choose this stack to act before the enemy in round one."
        button.toggle_mode = true
        button.button_pressed = selected >= 0
        button.disabled = busy or (selected < 0 and _orders.size() >= _opening())
        button.custom_minimum_size.y = 48
        button.pressed.connect(_toggle_order.bind(unit.cell))
        _orders_list.add_child(button)

func _skip_orders() -> bool:
    if busy or _opening() == 0 or _deploying(): return false
    if not issue_route("opening", []): return false
    _orders.clear()
    board.order_marks = {}
    _log("Marshal orders skipped. Highest speed + d6 total acts first.", DIM)
    return true

## Click your own stacks to put them in (or take them out of) the opening orders.
func _toggle_order(coordinates: Array) -> void:
    if busy or _opening() == 0 or _deploying(): return
    var unit := _unit_at(coordinates)
    if unit.is_empty() or not unit.player: return
    if unit.key in _orders: _orders.erase(unit.key)
    elif _orders.size() < _opening(): _orders.append(unit.key)
    else:
        _log("Your Tactics allow %d opening order%s. Click a numbered stack to take it back." % [_opening(), "" if _opening() == 1 else "s"], FOE)
        return
    board.order_marks = {}
    for i in _orders.size(): board.order_marks[_orders[i]] = i + 1
    board.queue_redraw()
    _refresh()

## Commits the selected opening orders and starts round 1. Skipping is a separate action.
func give_orders() -> bool:
    if _deploying(): return issue("deploy_done")
    if _opening() == 0 or _orders.is_empty(): return false
    var route: Array = []
    for key in _orders: route.append(units[key].cell)
    var names: Array[String] = []
    for key in _orders: names.append(_unit_label(key))
    if issue_route("opening", route):
        if not names.is_empty(): _log("Opening orders: %s act%s first." % [", then ".join(names), "s" if names.size() == 1 else ""], GOLD)
        _orders.clear()
        board.order_marks = {}
        return true
    return false

func _cell_clicked(cell: Vector2i) -> void:
    var coordinates := [cell.x, cell.y]
    if _deploying():
        if not busy and not auto_battle: _deploy_click(coordinates)
        return
    if _opening() > 0:
        if not busy: _toggle_order(coordinates)
        return
    if not busy and not auto_battle and _reckless_turn():
        _refuse_reckless()
        return
    if busy or auto_battle or not _human_turn(): return
    if _stepping():
        _step_click(coordinates)
        return
    if not _ability_id.is_empty():
        _aim_click(coordinates)
        return
    if board.modified_click or Input.is_key_pressed(KEY_SHIFT) or Input.is_key_pressed(KEY_CTRL):
        _toggle_waypoint(coordinates)
        return
    if not waypoints.is_empty():
        if coordinates in state.attackable and not _stand.is_empty() and coordinates == _hover_cell and _stand_matches_cell():
            issue_route("strike", _stand.path, cell)
        elif _unit_at(coordinates).is_empty():
            var route := _route_to(coordinates)
            if not route.is_empty() and route.size() <= _move_range(): issue_route("move", route)
            else: _log("Your route cannot reach that hex this turn.", FOE)
        return
    if coordinates in state.attackable:
        if coordinates == _hover_cell and not _stand.is_empty() and _stand_matches_cell():
            issue("strike", cell, Vector2i(_stand.from[0], _stand.from[1]))
        else:
            issue("attack", cell)   # engine picks: pin first, then the shortest walk
    elif coordinates in state.reachable: issue("move", cell)

func _cell_right_clicked(cell: Vector2i) -> void:
    if _deploying():
        if busy or auto_battle: return
        var piece := _obstacle_at([cell.x, cell.y])
        if not piece.is_empty() and piece.get("fieldwork", true): issue("remove_fieldwork", cell)
        else: _set_place_key("")
        return
    var unit := _unit_at([cell.x, cell.y])
    _pinned_key = unit.key if not unit.is_empty() else ""
    if unit.is_empty() and not waypoints.is_empty():
        _clear_route()
        _stand = _pick_stand()
        _update_status()
    _update_inspection()

# ── Deployment ────────────────────────────────────────────────────────────────

func _set_place_key(key: String) -> void:
    _place_key = key
    board.place_key = key
    board.queue_redraw()
    _update_inspection()
    _update_status()

## A click before the battle: pick up one of your stacks, put it on a hex of your zone
## (or swap it with another of yours), or build a fieldwork.
func _deploy_click(cell: Array) -> void:
    var unit := _unit_at(cell)
    var placing: bool = state.get("unit_placement", true)
    if placing and not unit.is_empty() and _mine(unit):
        if _place_key.is_empty(): _set_place_key(unit.key)
        elif _place_key == unit.key: _set_place_key("")
        else: place_unit(_place_key, cell)
        return
    if placing and not _place_key.is_empty():
        if cell in state.get("deploy_zone", []) and unit.is_empty() and _obstacle_at(cell).is_empty(): place_unit(_place_key, cell)
        else: _log("%s can only stand on a free hex of your deployment zone (inside the gold border)." % _unit_label(_place_key), FOE)
        return
    if _fieldwork_total() > 0 and unit.is_empty():
        issue("place_" + _fieldwork_kind, Vector2i(cell[0], cell[1]))
        return
    if not unit.is_empty(): _log("The enemy takes its own positions. Click one of your stacks to move it.", DIM)
    else: _log("Click one of your stacks first, then a hex of your deployment zone (inside the gold border) to stand it there.", DIM)

## Moves your stack `key` to `cell` in the deployment zone (onto another of yours: they swap).
func place_unit(key: String, cell: Array) -> bool:
    if busy or not _deploying() or not units.has(key): return false
    if not bridge.has_method("place_unit"):
        _log("This build cannot place stacks yet (UmmCombat.place_unit is missing). Finish placement to fight from the starting line.", FOE)
        return false
    var from: Array = units[key].cell
    var reply := _decode_reply(bridge.place_unit(int(cell[0]), int(cell[1]), int(from[0]), int(from[1]), _order_side()))
    if not reply.get("ok", false):
        _log(str(reply.get("error", "That stack cannot stand there.")), FOE)
        return false
    _place_key = ""
    board.place_key = ""
    _consume(reply)
    return true

func _deploy_hover(unit: Dictionary) -> Array:
    var placing: bool = state.get("unit_placement", true)
    var picked := _unit_label(_place_key) if not _place_key.is_empty() else ""
    if _hover_cell.is_empty():
        if not picked.is_empty(): return ["[b]DEPLOYMENT[/b]: click a hex inside the gold border for %s · Esc puts it down" % picked, ""]
        var tail := " (fieldworks: ochre hexes)" if _fieldwork_total() > 0 else ""
        var after := "hands over to %s" % _side_name("enemy") if _hotseat() and _side() == "player" else "starts the battle"
        return ["[b]DEPLOYMENT[/b]: click your stack, then a hex inside the gold border%s · Enter %s" % [tail, after], ""]
    if placing and not unit.is_empty() and _mine(unit):
        if picked.is_empty(): return ["Pick up %s, then click a hex inside the gold border to stand it there." % _unit_label(unit.key), "move"]
        if unit.key == _place_key: return ["Put %s down where it stands." % picked, "move"]
        return ["Swap %s with %s." % [picked, _unit_label(unit.key)], "move"]
    if not unit.is_empty(): return ["%s (enemy) — it takes its own position." % _unit_label(unit.key), "blocked"]
    var free: bool = _obstacle_at(_hover_cell).is_empty()
    if placing and not picked.is_empty():
        if free and _hover_cell in state.get("deploy_zone", []): return ["Stand %s here." % picked, "move"]
        return ["Outside your deployment zone: %s can only stand on a free hex inside the gold border." % picked, "blocked"]
    if _fieldwork_total() > 0 and free and _hover_cell in state.get("fieldwork_zone", []):
        return ["Build a %s here · right-click a piece to recover it." % _fieldwork_kind, "move"]
    return ["Click one of your stacks first, then a hex inside the gold border to stand it there.", "blocked"]

## Number key `index` (0 = key 1) presses that ability button, if it is there and enabled.
func _ability_key(index: int) -> void:
    var buttons := ability_buttons()
    if index < buttons.size() and not buttons[index].disabled: press_ability(str(buttons[index].get_meta("ability")))

func _defend() -> void:
    if not defend.disabled: issue("defend")

func _unhandled_key_input(event: InputEvent) -> void:
    if handover.visible:
        if event is InputEventKey and event.pressed and not event.echo and event.keycode in [KEY_ENTER, KEY_KP_ENTER, KEY_SPACE]:
            close_handover()
            get_viewport().set_input_as_handled()
        return
    if event is InputEventKey and event.pressed and not event.echo and (_opening() > 0 or _deploying()) \
            and event.keycode in [KEY_ENTER, KEY_KP_ENTER, KEY_SPACE]:
        give_orders()
        get_viewport().set_input_as_handled()
    elif event is InputEventKey and event.pressed and not event.echo and (event.keycode == KEY_C or (event.keycode >= KEY_1 and event.keycode <= KEY_9)):
        _ability_key(0 if event.keycode == KEY_C else event.keycode - KEY_1)   # C: the first ability, as Binding Thread always was
        get_viewport().set_input_as_handled()
    elif event is InputEventKey and event.pressed and not event.echo and event.keycode == KEY_ESCAPE and _deploying() and not _place_key.is_empty():
        _set_place_key("")
        get_viewport().set_input_as_handled()
    elif event is InputEventKey and event.pressed and not event.echo and event.keycode == KEY_ESCAPE and not _ability_id.is_empty():
        cancel_aim()
        get_viewport().set_input_as_handled()
    elif event is InputEventKey and event.pressed and not event.echo and _stepping() and event.keycode in [KEY_ENTER, KEY_KP_ENTER]:
        end_free_steps()
        get_viewport().set_input_as_handled()
    elif event is InputEventKey and event.pressed and not event.echo and event.keycode == KEY_D:
        _defend()
        get_viewport().set_input_as_handled()
    elif event is InputEventKey and event.pressed and not event.echo and event.keycode == KEY_ESCAPE and not waypoints.is_empty():
        _clear_route()
        _stand = _pick_stand()
        _update_status()
        get_viewport().set_input_as_handled()

func _schedule_ai() -> void:
    if _ai_scheduled or busy or state.is_empty() or state.result != "ongoing": return
    if _hotseat() and _auto_wish >= 0:
        _apply_auto()   # a tick made mid-animation
        return
    if _deploying():
        if auto_battle and not _hotseat(): issue("deploy_done")
        return
    if _opening() > 0: return      # only an explicit use/skip decision starts the battle
    if not _ai_plays(): return
    _ai_scheduled = true
    var first: bool = int(state.round) == 1 and not state.initiative.any(func(slot): return slot.acted)
    var pause := 0.85 if first and not auto_battle and not _hotseat() else 0.35
    await get_tree().create_timer(pause * animation_speed).timeout
    _ai_scheduled = false
    if confirm_retreat.visible: return
    if not busy and state.result == "ongoing" and not _deploying() and _ai_plays(): issue("ai")

## The engine's AI plays the active stack: the enemy's (or a mad stack's) against
## the AI, or the player's own on auto-battle; with two humans, what the engine
## says (a side on auto-battle, a mad stack).
func _ai_plays() -> bool:
    if _hotseat(): return bool(state.get("ai_turn", false))
    return auto_battle or not state.player_turn

func _show_result() -> void:
    turn_label.text = {"victory": "VICTORY — the field is yours", "defeat": "DEFEAT — the expedition has fallen", "retreat": "RETREAT — the survivors escape"}.get(state.result, state.result)
    turn_label.add_theme_color_override("font_color", GOLD)
    handover.hide()
    if state.get("skirmish") != null:
        _show_skirmish_result()
        return
    _log(turn_label.text, GOLD)
    var survivors: Array[String] = []
    var bitten := false
    for unit in state.survivors:
        survivors.append("%d %s%s" % [unit.count, str(unit.id).replace("_", " "), " (bitten)" if unit.get("bitten", false) else ""])
        bitten = bitten or unit.get("bitten", false)
    var text := "[b]SURVIVORS[/b]\n" + (", ".join(survivors) if not survivors.is_empty() else "None") + "\n\n"
    if bitten:
        text += "[color=#%s][b]BITTEN[/b]: bitten stacks may go mad in the next battle. End the day in a town you hold to cure them.[/color]\n\n" % MAD.to_html(false)
    var fallen: Array = state.get("fallen", [])
    if not fallen.is_empty():
        var names: Array[String] = []
        for id in fallen: names.append(str(id).capitalize())
        var fate := "lost with the battle" if state.result == "defeat" else "carried from the field, wounded (they sit out battles until healed)"
        text += "[b][color=#%s]FALLEN[/color][/b]\n%s — %s\n\n" % [FOE.to_html(false), ", ".join(names), fate]
    text += "[b]LOOT[/b]\n"
    if state.rewards.is_empty(): text += "None"
    for item in state.rewards: text += item.name + "\n"
    inspection.size.y = 284
    _show_inspection(text)
    _show_status("The battle is over.")
    board.set_hover("", "")
    return_button.show()
    return_button.grab_focus()

## A skirmish has no survivors to carry home and no loot: say who holds the field
## and send the player on to the result screen (losses for both sides).
func _show_skirmish_result() -> void:
    playtest_ended.emit(state)
    var winner := str(state.get("battle", {}).get("winner", ""))
    var conceded := str(state.get("conceded", ""))
    turn_label.text = ("%s HOLDS THE FIELD" % _side_name(winner).to_upper()) if not winner.is_empty() else "THE BATTLE IS OVER"
    if not conceded.is_empty(): turn_label.text += " — %s CONCEDED" % _side_name(conceded).to_upper()
    _log(turn_label.text, GOLD)
    # The verdict is in the turn line and what it cost is in the band above: here, only what comes next.
    inspection.size.y = 284
    var hint := "The button below lists what every stack lost on both sides, and offers a rematch, a swap or a new setup."
    if playtest_ended.has_connections():
        hint = "Review the losses and tactics, note what decided the fight, then continue or trade armies."
    _show_inspection("[color=#%s][b]WHAT NOW[/b][/color]\n%s" % [GOLD.to_html(false), hint])
    _show_status("The battle is over.")
    board.set_hover("", "")
    return_button.text = return_text
    return_button.show()
    return_button.grab_focus()

func _return() -> void:
    if busy or _returned or state.get("result", "ongoing") == "ongoing": return
    _returned = true
    finished.emit(state.duplicate(true))

func _log(message: String, colour := TEXT, actor := "") -> void:
    history.append(message)
    if history.size() > 200: history.pop_front()
    if not actor.is_empty() and units.has(actor):
        colour = FRIEND if units[actor].player else FOE
    log_view.append_text("[color=#%s]%s[/color]\n" % [colour.to_html(false), message.replace("[", "[lb]")])

# ── Companion tips ────────────────────────────────────────────────────────────

func _build_tip_panel() -> void:
    # Over the log strip, never over the board: the stack acting stays in view.
    tip_panel = Panel.new()
    tip_panel.name = "CompanionTip"
    tip_panel.position = Vector2(24, 670)
    tip_panel.size = Vector2(1232, 120)
    tip_panel.mouse_filter = Control.MOUSE_FILTER_STOP
    tip_panel.mouse_default_cursor_shape = Control.CURSOR_POINTING_HAND
    var style := StyleBoxFlat.new()
    style.bg_color = Color("2a2218")
    style.border_color = GOLD.darkened(0.25)
    style.set_border_width_all(2)
    tip_panel.add_theme_stylebox_override("panel", style)
    tip_panel.gui_input.connect(func(event: InputEvent):
        if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
            dismiss_tip()
            tip_panel.accept_event())
    add_child(tip_panel)
    var frame := Panel.new()
    frame.position = Vector2(10, 8)
    frame.size = Vector2(104, 104)
    frame.mouse_filter = Control.MOUSE_FILTER_IGNORE
    var frame_style := StyleBoxFlat.new()
    frame_style.bg_color = Color("191610")
    frame_style.border_color = Color("806037")
    frame_style.set_border_width_all(1)
    frame.add_theme_stylebox_override("panel", frame_style)
    tip_panel.add_child(frame)
    tip_portrait = TextureRect.new()
    tip_portrait.position = Vector2(2, 2)
    tip_portrait.size = Vector2(100, 100)
    tip_portrait.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
    tip_portrait.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
    tip_portrait.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST
    tip_portrait.mouse_filter = Control.MOUSE_FILTER_IGNORE
    frame.add_child(tip_portrait)
    tip_speaker = _label(Vector2(130, 10), Vector2(900, 26), 18)
    tip_speaker.add_theme_color_override("font_color", GOLD)
    tip_speaker.reparent(tip_panel, false)
    var hint := _label(Vector2(930, 12), Vector2(290, 20), 12)
    hint.text = "click to close · the battle goes on"
    hint.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
    hint.add_theme_color_override("font_color", DIM)
    hint.reparent(tip_panel, false)
    tip_text = _label(Vector2(130, 38), Vector2(1086, 76), 19)
    tip_text.reparent(tip_panel, false)
    tip_panel.hide()

## The exchanges due in this reply, in order: state.exchanges, or (an older
## bridge) state.tip shown after the reply's last event.
func _due_exchanges(reply: Dictionary) -> Array:
    var next: Dictionary = reply.get("state", {})
    var out: Array = []
    if next.get("exchanges") is Array:
        for exchange in next.exchanges:
            if exchange is Dictionary and not exchange.is_empty(): out.append(exchange)
        return out
    if next.get("tip") is Dictionary and not next.tip.is_empty():
        var tip: Dictionary = next.tip.duplicate()
        tip["after_event"] = reply.get("events", []).size()
        out.append(tip)
    return out

## Shows one tip or exchange now (all its lines, in order).
func show_tip(tip: Dictionary) -> void:
    await _play_exchange(tip)

## Plays an exchange line by line: a speech bubble over the speaker's stack, the
## tip panel (portrait, name, line) and the log ("Drest: “…”"). Each line but the
## last holds the battle for a readable pause; the last stays up while it goes on.
## A click on the panel skips the rest (still logged).
func _play_exchange(exchange: Dictionary) -> void:
    var lines: Array = exchange.get("lines", [])
    if lines.is_empty():
        lines = [{"speaker": exchange.get("speaker", ""), "text": exchange.get("text", "")}]
        lines.append_array(exchange.get("reply", []))
    tip_shown = str(exchange.get("id", ""))
    _tip_serial += 1
    var serial := _tip_serial
    var words := 0
    for index in lines.size():
        var line: Dictionary = lines[index]
        var speaker := str(line.get("speaker", ""))
        var text := str(line.get("text", ""))
        words += text.split(" ", false).size()
        _log("%s: “%s”" % [speaker, text], GOLD)
        if serial != _tip_serial:   # dismissed: the rest goes to the log only
            spoken.append({"id": tip_shown, "speaker": speaker, "text": text, "on_board": false, "skipped": true})
            continue
        _show_line_in_panel(speaker, text)
        var bubble := _speech_bubble(speaker, text)
        spoken.append({"id": tip_shown, "speaker": speaker, "text": text, "on_board": bubble.get_parent() != self})
        var seconds := _line_seconds(text)
        if index < lines.size() - 1:
            await get_tree().create_timer(seconds).timeout
            if serial != _tip_serial and is_instance_valid(bubble): bubble.queue_free()
        else:
            _fade_bubble_later(bubble, seconds)
    if serial == _tip_serial: _hide_tip_later(serial, words)

## How long one line stays readable (scaled like the animations).
func _line_seconds(text: String) -> float:
    return clampf(1.2 + text.split(" ", false).size() * 0.3, 1.8, 4.5) * animation_speed

func _show_line_in_panel(speaker: String, text: String) -> void:
    var portrait := "portrait." + speaker.to_lower().replace(" ", "_")
    tip_portrait.texture = Art.texture(portrait if Art.has_art(portrait) else "portrait.default")
    tip_speaker.text = speaker.to_upper()
    tip_text.text = "“%s”" % text
    tip_panel.show()

func _hide_tip_later(serial: int, words: int) -> void:
    await get_tree().create_timer(clampf(4.0 + words * 0.35, 7.0, 14.0)).timeout
    if serial == _tip_serial: dismiss_tip()

func dismiss_tip() -> void:
    _tip_serial += 1
    tip_panel.hide()
    if is_instance_valid(speech_bubble): speech_bubble.queue_free()

## The standing stack a speaker ("Drest") is on the board, or "".
func _speaker_key(speaker: String) -> String:
    var found := ""
    for unit in state.get("units", []):
        if int(unit.count) <= 0: continue
        if str(unit.name) == speaker or str(unit.id) == speaker.to_lower():
            if unit.player: return unit.key
            if found.is_empty(): found = unit.key
    return found

## A speech bubble over the speaker's stack (it follows the stack as it moves);
## off the board (not fighting, or fallen) it sits at the top of the field.
func _speech_bubble(speaker: String, text: String) -> Control:
    if is_instance_valid(speech_bubble): speech_bubble.queue_free()
    var key := _speaker_key(speaker)
    var actor: Node2D = board.actors.get(key) if not key.is_empty() else null
    var on_board: bool = actor != null and actor.visible
    var bubble := Panel.new()
    bubble.name = "SpeechBubble"
    bubble.mouse_filter = Control.MOUSE_FILTER_IGNORE
    bubble.z_index = 40
    var style := StyleBoxFlat.new()
    style.bg_color = Color("1d1810", 0.95)
    style.border_color = GOLD if on_board and units.get(key, {}).get("player", true) else (DIM if not on_board else FOE)
    style.set_border_width_all(2)
    bubble.add_theme_stylebox_override("panel", style)
    if on_board: actor.add_child(bubble)
    else: add_child(bubble)
    var name_label := Label.new()
    name_label.name = "Speaker"
    name_label.text = speaker.to_upper()
    name_label.mouse_filter = Control.MOUSE_FILTER_IGNORE
    name_label.add_theme_font_size_override("font_size", 12)
    name_label.add_theme_color_override("font_color", GOLD)
    bubble.add_child(name_label)
    var line := Label.new()
    line.name = "Line"
    line.text = text
    line.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
    line.mouse_filter = Control.MOUSE_FILTER_IGNORE
    line.add_theme_font_size_override("font_size", 15)
    line.add_theme_color_override("font_color", TEXT)
    bubble.add_child(line)
    var font: Font = line.get_theme_font("font")
    var width := clampf(font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, 15).x + 4.0, 60.0, 280.0)
    var rows := maxi(1, roundi(font.get_multiline_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, width - 4.0, 15).y / font.get_height(15)))
    var height := rows * (font.get_height(15) + 1.0) + 4.0   # the label's own line height, plus room
    width = maxf(width, font.get_string_size(name_label.text, HORIZONTAL_ALIGNMENT_LEFT, -1, 12).x + 4.0)
    name_label.position = Vector2(8, 4)
    name_label.size = Vector2(width, 16)
    line.position = Vector2(8, 20)
    line.size = Vector2(width, height)
    bubble.size = Vector2(width + 16, height + 26)
    if not on_board:
        bubble.position = Vector2(40, 196)
    else:
        # Above the head (below it on the top row), kept inside the field.
        var above := actor.position.y - 62.0 - bubble.size.y >= -8.0
        var x := clampf(-bubble.size.x / 2.0, 4.0 - actor.position.x, board.size.x - 4.0 - bubble.size.x - actor.position.x)
        bubble.position = Vector2(x, -62.0 - bubble.size.y if above else 50.0)
        var tail := Polygon2D.new()
        tail.name = "Tail"
        var tip := Vector2(0, -54) if above else Vector2(0, 40)
        var root_x := clampf(0.0, bubble.position.x + 12.0, bubble.position.x + bubble.size.x - 12.0)
        var edge := bubble.position.y + (bubble.size.y - 1.0 if above else 1.0)
        var origin := bubble.position   # actor-local points into the bubble's own space
        tail.polygon = PackedVector2Array([Vector2(root_x - 7, edge) - origin, Vector2(root_x + 7, edge) - origin, tip - origin])
        tail.color = style.border_color
        tail.z_index = -1
        bubble.add_child(tail)
    speech_bubble = bubble
    return bubble

func _fade_bubble_later(bubble: Control, seconds: float) -> void:
    await get_tree().create_timer(seconds).timeout
    if not is_instance_valid(bubble): return
    var fade := create_tween()
    fade.tween_property(bubble, "modulate:a", 0.0, 0.3 * animation_speed)
    await fade.finished
    if is_instance_valid(bubble): bubble.queue_free()

# ── Reckless stacks ───────────────────────────────────────────────────────────

## The active stack is the player's and reckless (Aldren): he takes no orders.
func _reckless_turn() -> bool:
    if state.get("result", "") != "ongoing" or _deploying() or _opening() > 0: return false
    if state.get("auto_turn", false): return true
    var unit: Dictionary = units.get(state.get("active", ""), {})
    return unit.get("player", false) and unit.get("reckless", false)

func _refuse_reckless() -> bool:
    _log("%s charges on his own and takes no orders." % _unit_name(state.get("active", "")), FOE)
    return false

## The first event of a turn the session played itself: a beat after the
## player's action, then "CHARGES!" over the reckless stack, the turn line and
## the log say it is his own doing. Returns the stack's key.
func _announce_charge(event: Dictionary) -> String:
    var key := str(event.get("unit", ""))
    if not units.get(key, {}).get("reckless", false):
        key = ""
        for unit in state.get("units", []):
            if unit.player and unit.get("reckless", false) and int(unit.count) > 0:
                key = unit.key
                break
    if key.is_empty(): return "?"
    await get_tree().create_timer(0.45 * animation_speed).timeout
    turn_label.text = "ROUND %d   ·   %s CHARGES ON HIS OWN   ·   he takes no orders" % [state.get("round", 1), _unit_name(key).to_upper()]
    turn_label.add_theme_color_override("font_color", CHARGE)
    _show_status("[color=#%s]%s charges on his own: he picks his own fight and takes no orders.[/color]" % [CHARGE.to_html(false), _unit_name(key)])
    _log("%s charges on his own — he takes no orders." % _unit_label(key), CHARGE)
    board.highlight_key = key
    board.queue_redraw()
    var actor: Node2D = board.actors.get(key)
    if actor and actor.visible:
        board.float_text(actor, "CHARGES!", CHARGE, 0.9 * animation_speed)
        await get_tree().create_timer(0.4 * animation_speed).timeout
    return key
