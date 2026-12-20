extends SceneTree
## Side-by-side live 1x comparison of parametric motion presets V1, V2, V3
## for seven units at a time travelling 4 hexes A -> B -> A with a strike at each end.
const Figure := preload("res://scripts/battle_figure.gd")
const Motion := preload("res://scripts/battle_motion.gd")
const FACTIONS := {
    "cruths": {
        "title": "CRUTHS",
        "units": [
            ["woad_runner", "Woad Runner", false], ["cruth_slinger", "Slinger", true],
            ["painted_blade", "Painted Blade", false], ["gododdin_rider", "Gododdin Rider", false],
            ["teulu", "Teulu", false], ["cruth_defender", "Tarian", false], ["cruth_booster", "Carnyx", false],
        ]
    },
    "giantkin": {
        "title": "GIANTKIN",
        "units": [
            ["hill_giant", "Hill Giant", false], ["giant_slinger", "Stone Slinger", true],
            ["giant_mauler", "Mauler", false], ["giant_guard", "Stone Guard", false],
            ["frost_giant", "Frost Giant", false], ["giantkin_keeper", "Pass Keeper", false], ["giantkin_breaker", "Ridge Breaker", false],
        ]
    },
    "reedfolk": {
        "title": "REEDFOLK",
        "units": [
            ["reed_poler", "Poler", false], ["reed_hunter", "Marsh Hunter", true],
            ["reed_weaver", "Screen Weaver", false], ["reed_bow", "Skiff Bowman", true],
            ["reed_pilot", "Channel Pilot", false], ["reedfolk_pilot", "Willow Ferrier", false], ["reedfolk_weaver", "Marsh Warden", false],
        ]
    },
    "below": {
        "title": "THE VEINED",
        "units": [
            ["vein_grub", "Vein Grub", false], ["vein_spitter", "Spitter", true],
            ["vein_feeder", "Feeder", false], ["vein_caller", "Blight Caller", false],
            ["vein_hunter", "Vein Hunter", false], ["below_hunter", "Brood Hunter", false], ["below_caller", "Brood Caller", false],
        ]
    },
    "symmachy": {
        "title": "TOMB COURTS",
        "units": [
            ["levy_spearman", "Levy Spearman", false], ["desert_archer", "Desert Archer", true],
            ["tomb_mummy", "Royal Mummy", false], ["scorpion_rider", "Scorpion Rider", false],
            ["wind_djinn", "Wind Djinn", false], ["symmachy_defender", "Hypaspist", false], ["symmachy_booster", "Auletes", false],
        ]
    },
    "symmachy_extended": {
        "title": "TOMB COURTS · ALLIES",
        "units": [
            ["dune_stalker", "Dune Stalker", true], ["storm_caller", "Storm Caller", true],
            ["pharaoh_lich", "Pharaoh Lich", true], ["armoured_warrior", "Armoured Warrior", false],
            ["rider_archer", "Rider Archer", true], ["rider_knight", "Rider Knight", false], ["shariw_scout", "Shariw'a Scout", true],
        ]
    },
}
var faction_id := "cruths"
var out_dir := ""
const VERSIONS := ["v1", "v2", "v3"]
const GOLD := Color("f5ca7a")
const STEPS := 4
const HEX_STEP := 64.0
const LANE_X := [176.0, 540.0, 904.0]
const LANE_W := 352.0
const ROW_Y0 := 86.0
const ROW_H := 100.0
const PANEL_H := 90.0

var canvas := Node2D.new()
var actors := [] # [{base, sprite, x_a, x_b, y, ranged, tuning}]

func _initialize() -> void:
    _run.call_deferred()

func _text(words: String, x: float, y: float, width: float, size: int, tint: Color, align := HORIZONTAL_ALIGNMENT_LEFT) -> void:
    var label := Label.new()
    label.text = words
    label.add_theme_color_override("font_color", tint)
    label.add_theme_font_size_override("font_size", size)
    label.horizontal_alignment = align
    label.position = Vector2(x, y)
    label.size.x = width
    canvas.add_child(label)

func _track_visual(x_a: float, y: float) -> void:
    var line := Line2D.new()
    line.width = 2.0
    line.default_color = Color("3a565e")
    line.points = PackedVector2Array([Vector2(x_a, y + 6), Vector2(x_a + STEPS * HEX_STEP, y + 6)])
    canvas.add_child(line)
    for step in range(STEPS + 1):
        var cx := x_a + step * HEX_STEP
        var pad := Polygon2D.new()
        var pts := PackedVector2Array()
        for k in 6:
            var ang := float(k) * TAU / 6.0
            pts.append(Vector2(cx + cos(ang) * 24.0, y + 6.0 + sin(ang) * 7.0))
        pad.polygon = pts
        pad.color = Color("324d55") if step == 0 or step == STEPS else Color("273e45")
        canvas.add_child(pad)
        var rim := Line2D.new()
        pts.append(pts[0])
        rim.points = pts
        rim.width = 1.2
        rim.default_color = Color("6b8b8e") if step == 0 or step == STEPS else Color("435e66")
        canvas.add_child(rim)

func _add_shadow(parent: Node2D) -> void:
    var pts := PackedVector2Array()
    for i in 20:
        var a := float(i) * TAU / 20.0
        pts.append(Vector2(cos(a) * 19.0, sin(a) * 6.5 + 7.0))
    var shadow := Polygon2D.new()
    shadow.polygon = pts
    shadow.color = Color(0.04, 0.07, 0.08, 0.55)
    parent.add_child(shadow)

func _build() -> void:
    RenderingServer.set_default_clear_color(Color("0f1e24"))
    var spec: Dictionary = FACTIONS.get(faction_id, FACTIONS["cruths"])
    var units: Array = spec.units
    _text("%s   /   Motion versions V1 – V3" % spec.title, 24, 12, 640, 26, GOLD)
    _text("Live 1× battle speed  ·  4-hex A → B → A  ·  Strike · Recoil on return", 680, 20, 576, 15, Color("c0d5d4"), HORIZONTAL_ALIGNMENT_RIGHT)
    for col in VERSIONS.size():
        var key: String = VERSIONS[col]
        var p := Motion.preset(key)
        var tag := "%s   (speed ×%.2f · fluidity ×%.2f)" % [p.label, float(p.animation_speed), float(p.fluidity)]
        _text(tag, LANE_X[col], 54, LANE_W, 13, GOLD if key == Motion.DEFAULT_PRESET else Color("d8e6e4"), HORIZONTAL_ALIGNMENT_CENTER)
    for row in units.size():
        var id: String = units[row][0]
        var title: String = units[row][1]
        var ranged: bool = units[row][2]
        var y_top := ROW_Y0 + row * ROW_H
        var foot_y := y_top + 57.0
        var label_bg := ColorRect.new()
        label_bg.position = Vector2(24, y_top)
        label_bg.size = Vector2(142, PANEL_H)
        label_bg.color = Color("18292f")
        canvas.add_child(label_bg)
        _text(title, 32, y_top + 22, 128, 15, Color("fff0d6"))
        var base_motion: Motion = null
        for col in VERSIONS.size():
            var key: String = VERSIONS[col]
            var tuning := Motion.preset(key)
            var lx: float = LANE_X[col]
            var panel := ColorRect.new()
            panel.position = Vector2(lx, y_top)
            panel.size = Vector2(LANE_W, PANEL_H)
            panel.color = Color("233b42") if key == Motion.DEFAULT_PRESET else Color("1d3036")
            canvas.add_child(panel)
            var x_a := lx + 48.0
            var x_b := x_a + STEPS * HEX_STEP
            _track_visual(x_a, foot_y)
            var base := Node2D.new()
            base.position = Vector2(x_a, foot_y)
            canvas.add_child(base)
            _add_shadow(base)
            var sprite := Figure.new()
            sprite.tuning = tuning
            base.add_child(sprite)
            sprite.configure(id, Art.battle_unit(id), 61.0, false)
            base_motion = sprite.motion
            if base_motion:
                var sec := base_motion.travel_seconds(1.0, tuning)
                var cyc := base_motion.stride_cycle_seconds(1.0, tuning)
                var fps := float(base_motion.walk.size()) / cyc
                var ratio := base_motion.stride_cycles_per_hex(tuning)
                _text("%.2fs/hex · %.1f fps · %.2f cyc/hex" % [sec, fps, ratio], lx + 8, y_top + 73, LANE_W - 16, 11, Color("9cb8b8"), HORIZONTAL_ALIGNMENT_RIGHT)
            actors.append({"base": base, "sprite": sprite, "x_a": x_a, "x_b": x_b, "y": foot_y, "ranged": ranged, "tuning": tuning})
        if base_motion:
            _text("base %.2fs / %.2fs" % [base_motion.seconds_per_hex, base_motion.walk_cycle_seconds], 32, y_top + 46, 128, 11, Color("8da8a8"))

func _run_leg(entry: Dictionary, forward: bool) -> void:
    var base: Node2D = entry.base
    var sprite: Figure = entry.sprite
    var m := sprite.motion
    if not m: return
    var tuning: Dictionary = entry.tuning
    var sec := m.travel_seconds(1.0, tuning)
    var cycles := m.stride_cycles_per_hex(tuning)
    var dir := 1.0 if forward else -1.0
    var start_x: float = entry.x_a if forward else entry.x_b
    var phase := 0.0
    sprite.rest()
    sprite.face(Vector2(dir, 0))
    for step in range(1, STEPS + 1):
        var next_pos := Vector2(start_x + dir * step * HEX_STEP, entry.y)
        var tween := base.create_tween().set_parallel()
        tween.tween_method(sprite.stride, phase, phase + cycles, sec)
        tween.tween_property(base, "position", next_pos, sec)
        phase += cycles
        await tween.finished
    await sprite.strike(Vector2(dir * 64.0, 0), entry.ranged, 1.0)
    await create_timer(m.recovery_seconds(1.0, tuning) + 0.04).timeout
    sprite.rest()
    sprite.face(Vector2(dir, 0))
    if not forward:
        var impact := sprite.create_tween()
        impact.tween_method(sprite.recoil, 0.0, 1.0, m.hit_duration(1.0, tuning))
        await impact.finished
        sprite.rest()

func _run() -> void:
    for arg in OS.get_cmdline_user_args():
        if arg.begins_with("--faction="):
            faction_id = arg.substr(10)
        elif out_dir.is_empty():
            out_dir = arg
    root.mode = Window.MODE_WINDOWED
    root.size = Vector2i(1280, 800)
    root.add_child(canvas)
    _build()
    await create_timer(0.40).timeout
    for entry in actors:
        _run_leg(entry, true)
    await create_timer(0.68).timeout
    if not out_dir.is_empty():
        var fname := "cruth-motion-versions.png" if faction_id == "cruths" else "%s-motion-versions.png" % faction_id
        root.get_texture().get_image().save_png(out_dir.path_join(fname))
    await create_timer(1.82).timeout
    for entry in actors:
        _run_leg(entry, false)
    await create_timer(3.00).timeout
    quit()
