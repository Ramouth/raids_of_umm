extends Node2D
## Short-lived board-space effects. All timing follows combat playback speed.
var phase := 0.0
var effect: String
var travel: Vector2
var tint: Color

static func play(board: Node, kind: String, origin: Vector2, delta: Vector2, colour: Color, seconds: float) -> Tween:
    var fx := new()
    fx.position = origin
    fx.effect = kind
    fx.travel = delta
    fx.tint = colour
    fx.z_index = 17
    board.add_child(fx)
    var motion := fx.create_tween()
    motion.tween_method(fx.advance, 0.0, 1.0, seconds)
    motion.tween_callback(fx.queue_free)
    return motion

func advance(t: float) -> void:
    phase = t
    queue_redraw()

func _flight(t: float) -> Vector2:
    var lift := minf(54.0, travel.length() * (0.23 if effect == "stone" else 0.09))
    return travel * t + Vector2.UP * (4.0 * t * (1.0 - t) * lift)

func _draw() -> void:
    var t := phase
    var fade := 1.0 - t
    match effect:
        "arrow", "stone", "orb":
            var tip := _flight(t)
            var aim := (tip - _flight(t - 0.01)).normalized()
            var wing := aim.orthogonal()
            for i in 9:
                var a := maxf(0, t - i * 0.018)
                draw_line(_flight(a), _flight(maxf(0, a - 0.018)), Color(tint, 0.67 - i * 0.07), 6.0 - i * 0.55, true)
            if effect == "arrow":
                draw_line(tip - aim * 27, tip, Color("432b20"), 4, true)
                draw_line(tip - aim * 27, tip, Color("ffd998"), 1.6, true)
                for side in [-1, 1]:
                    draw_line(tip, tip - aim * 8 + wing * 4 * side, Color.WHITE, 2, true)
                    draw_line(tip - aim * 20, tip - aim * 27 + wing * 3 * side, tint, 2, true)
            elif effect == "stone":
                draw_circle(tip, 7, Color("392923"), true, -1, true)
                draw_circle(tip + Vector2.UP, 5, Color("927764"), true, -1, true)
                draw_circle(tip + Vector2.from_angle(13*t)*3, 2, Color("ffeaba"))
            else:
                for i in 4: draw_circle(tip, 16 - i * 3, Color(tint, 0.18 + i * 0.09))
                draw_circle(tip, 4, Color.WHITE)
        "slash":
            var angle := travel.angle()
            for i in 12:
                var a := angle + t * 3.2 - 1.4 - i * 0.115
                var radius := 26.0 + i * 0.45
                var centre := -travel.normalized() * 22.0
                draw_arc(centre, radius, a - 0.13, a, 5, Color(tint, sin(t * PI)), 8.0 - 0.6*i, true)
                draw_arc(centre, radius, a - 0.13, a, 5, Color(Color.WHITE, sin(t * PI)), 3.0 - 0.2*i, true)
        "dust":
            for i in 6:
                var p := Vector2(i * 5 - 12, -t * (8 + i % 3 * 5)) - travel.normalized() * 9 * t
                draw_circle(p, 2 + t * 6, Color(tint, 0.42 * fade))
        "cast":
            for i in 10:
                var a := i * TAU / 10 + 3 * t
                var p := Vector2(cos(a), 0.52 * sin(a)) * (30.0 - 19.0*t) + Vector2.UP * t * 42
                draw_circle(p, 5, Color(tint, 0.34 * fade))
                draw_circle(p, 2, Color(Color.WHITE, fade))
        "sparks":
            for i in 14:
                var v := Vector2.from_angle(i * 2.4) * (22 + (i*13)%24)
                var p := v * t + Vector2.DOWN * 21 * t * t
                draw_line(p - v * 0.24 * fade, p, Color(tint if i % 2 else Color.WHITE, fade), 2.6, true)
