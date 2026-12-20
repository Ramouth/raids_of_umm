extends SceneTree
## Review each clip at double duration. The same resources drive live battles.
const Figure := preload("res://scripts/battle_figure.gd")
const NAMES := {"woad_runner":"Woad Runner", "cruth_slinger":"Slinger", "painted_blade":"Painted Blade",
    "gododdin_rider":"Gododdin Rider", "teulu":"Teulu", "cruth_defender":"Tarian", "cruth_booster":"Carnyx"}
const GOLD := Color("f5ca7a")
var canvas := Node2D.new()

func _initialize() -> void:
    _run.call_deferred()

func _text(words: String, x: float, y: float, width: float, height: int, tint: Color, centred := true) -> void:
    var label := Label.new()
    label.text = words
    label.add_theme_color_override("font_color", tint)
    label.add_theme_font_size_override("font_size", height)
    label.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER if centred else HORIZONTAL_ALIGNMENT_LEFT
    label.position = Vector2(x, y)
    label.size.x = width
    canvas.add_child(label)

func _row(y: float, caption: String) -> void:
    var panel := ColorRect.new()
    panel.position = Vector2(26, y-126)
    panel.size = Vector2(1228,154)
    panel.color = Color("23383e")
    canvas.add_child(panel)
    _text(caption, 48, y-100, 88, 16, GOLD, false)
    for i in NAMES.size():
        var id: String = NAMES.keys()[i]
        var base := Node2D.new()
        base.position = Vector2(216 + i*157, y)
        canvas.add_child(base)
        var sprite := Figure.new()
        base.add_child(sprite)
        sprite.configure(id, Art.battle_unit(id), 102, false)
        _cycle(sprite, caption, id == "cruth_slinger")

func _cycle(sprite: Figure, caption: String, ranged: bool) -> void:
    var m := sprite.motion
    if not m or caption == "STAND": return
    await create_timer(0.7).timeout
    while is_instance_valid(sprite):
        match caption:
            "WALK":
                for i in 2:
                    var step := sprite.create_tween()
                    step.tween_method(sprite.stride, 0.0, 1.0, m.stride_cycle_seconds(2.0, sprite.tuning))
                    await step.finished
                sprite.rest()
                await create_timer(0.6).timeout
            "ATTACK":
                await sprite.strike(Vector2(68,0), ranged, 2.0)
                await create_timer(m.recovery_seconds(2.0, sprite.tuning) + 0.48).timeout
            "HIT":
                var recoil := sprite.create_tween()
                recoil.tween_method(sprite.recoil, 0.0, 1.0, m.hit_duration(2.0, sprite.tuning))
                await recoil.finished
                sprite.rest()
                await create_timer(0.63).timeout

func _run() -> void:
    root.mode = Window.MODE_WINDOWED
    root.size = Vector2i(1280,800)
    root.add_child(canvas)
    RenderingServer.set_default_clear_color(Color("0f1e24"))
    _text("CRUTHS    /    Battle animations", 32, 18, 660, 30, GOLD, false)
    _text("Pose review     ·     Half speed", 870, 28, 380, 18, Color("c0d5d4"))
    for i in NAMES.size():
        _text(NAMES.values()[i], 138 + i*157, 83, 156, 17, Color("fff0d6"))
    _row(244, "STAND")
    _row(410, "WALK")
    _row(576, "ATTACK")
    _row(742, "HIT")
    await create_timer(1.235).timeout
    if not OS.get_cmdline_user_args().is_empty():
        root.get_texture().get_image().save_png(OS.get_cmdline_user_args()[0].path_join("cruth-motion.png"))
    await create_timer(4.5).timeout
    quit()
