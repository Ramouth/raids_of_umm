extends Node2D
## Short-lived, board-local particles. No combat RNG or wall-clock time.
const PALETTE := {
    "spore_burst":"c4fa53", "blight":"c088fa", "venom_gas":"a9dc46", "black_sun":"bc83ff",
    "skybreak":"8eeaff", "word_of_ruin":"ff506b", "sandburst":"ffc166", "shatterstone":"d8c5a5",
    "thorn_lash":"b5f25a", "bramble_ring":"94ce49", "grasping_roots":"9ef068", "call_grove":"90d060",
    "binding_thread":"e4a0ff", "grave_bind":"ffe5a0", "barbed_tongue":"ff638c", "hook":"85f2df",
    "deep_mire":"55e7dc", "desert_wind":"84f8ff", "tailwind":"8beaff", "reed_screen":"84d993",
    "ferry_signal":"74ead5", "cut_channel":"62f4eb", "beacon_fire":"ff8943", "fire_pots":"ff753a",
    "scree_fall":"bddeff", "barb_snare":"ff88b7", "caltrops":"dcd3b5", "pinning_stakes":"f7c989",
    "item_ward":"91caff", "item_march":"9feee1", "shield_leap":"92cfff", "hold_the_line":"8fceff"
}
const TETHERS := ["thorn_lash", "barbed_tongue", "hook", "drag_out", "binding_thread"]
var spell: String
var stage: String
var tint: Color
var travel: Vector2
var drift: Vector2
var phase := 0.0

static func colour(id: String) -> Color:
    return Color(PALETTE.get(id.trim_suffix("_ally").trim_suffix("_basic"), "ffd26c"))

static func play(board: Node, id: String, kind: String, at: Vector2, seconds: float,
        delta := Vector2.ZERO, scatter := Vector2.ZERO) -> Tween:
    var fx := new()
    fx.position = at
    fx.spell = id.trim_suffix("_ally").trim_suffix("_basic")
    fx.stage = kind
    fx.tint = colour(id)
    fx.travel = delta
    fx.drift = scatter
    fx.z_index = 3  # Between the figures and their badges.
    board.add_child(fx)
    var tween := fx.create_tween()
    tween.tween_method(fx.advance, 0.0, 1.0, seconds)
    tween.tween_callback(fx.queue_free)
    return tween

func advance(t: float) -> void:
    phase = t
    queue_redraw()

func _glow(p: Vector2, radius: float, intensity: float) -> void:
    for i in range(4, 0, -1):
        draw_circle(p, radius * i, Color(tint, intensity * 0.38 / i), true, -1, true)
    draw_circle(p, radius * 0.53, Color(tint.lightened(0.82), intensity), true, -1, true)

func _spark(p: Vector2, r: float, c: Color) -> void:
    draw_colored_polygon(PackedVector2Array([p+Vector2.UP*r, p+Vector2(0.18,-0.18)*r,
        p+Vector2.RIGHT*r*0.68, p+Vector2(0.18,0.18)*r, p+Vector2.DOWN*r,
        p+Vector2(-0.18,0.18)*r, p+Vector2.LEFT*r*0.68, p+Vector2(-0.18,-0.18)*r]), c)

func _sigil(t: float) -> void:
    var fade := sin(PI*t)
    var r := 12.0 + 14.0 * sin(t*PI*0.65)
    for i in 6:
        var a := i*TAU/6 + t*1.6
        var v := Vector2.from_angle(a)
        draw_arc(Vector2.ZERO, r, a+0.12, a+0.92, 12, Color(tint, fade), 1.5, true)
        draw_line(v*r, Vector2.from_angle(a+TAU/3)*r, Color(tint, 0.48*fade), 1, true)
        _spark(v*r, 4.5, Color(tint.lightened(0.6), fade))
        _glow(v*(1-t)*32, 2, fade)
    _glow(Vector2.ZERO, 7*t, fade)

func _point(t: float) -> Vector2:
    var lift := minf(75, travel.length() * (0.32 if stage == "lob" else 0.10))
    return travel*t + drift*t*t*t + Vector2.UP*4*t*(1-t)*lift

func _tether(t: float) -> void:
    var normal := travel.normalized().orthogonal()
    var path := PackedVector2Array([Vector2.ZERO])
    var start := Vector2.ZERO
    for i in range(1, 49):
        var u := i*t/48
        var wave := sin(PI*u) * (sin(12*u-7*t)*9 if spell in ["thorn_lash","binding_thread"] else -12*(1-t))
        var tip := travel*u + normal*wave
        path.append(tip)
        if i%5 == 0 and spell in ["thorn_lash","barbed_tongue"]:
            var barb := normal*(1 if i%2 else -1)*8 - travel.normalized()*5
            draw_colored_polygon(PackedVector2Array([start, tip, tip+barb]), tint)
        start = tip
    draw_polyline(path, tint.darkened(0.7), 5.5, true)
    draw_polyline(path, tint, 3.8, true)
    draw_polyline(path, tint.lightened(0.7), 1.1, true)
    if spell in ["hook","drag_out"]:
        draw_arc(start, 6, travel.angle()-2, travel.angle()+2, 14, Color("fff3d4"), 3, true)
    _glow(start, 4, 1)

func _flight(t: float) -> void:
    if spell in TETHERS:
        _tether(t)
        return
    var tip := _point(t)
    for i in range(15, 0, -1):
        var u := maxf(0, t-i*0.018)
        var a := 1.0-i/16.0
        var p := _point(u)
        draw_line(p, _point(minf(u+0.019,t)), Color(tint, a*0.76), 8*a, true)
        if i%2:
            _glow(p + Vector2.from_angle(i*2.4+t*8)*i*0.78, 1.8, a)
    _glow(tip, 6, 1)
    match spell:
        "black_sun", "word_of_ruin":
            draw_circle(tip, 9, Color("1b0e2c"), true, -1, true)
            draw_arc(tip, 9, t*9, t*9+5.4, 32, tint.lightened(0.6), 2, true)
        "spore_burst", "venom_gas", "blight":
            for i in 5:
                var p := tip + Vector2.from_angle(t*9+i*TAU/5)*8
                draw_circle(p, 3.3, tint, true, -1, true)
                draw_circle(p+Vector2(-1,-1), 1.3, Color.WHITE)
        "shatterstone", "sling_stone", "scree_fall":
            draw_circle(tip, 7, Color("524031"), true, -1, true)
            draw_circle(tip+Vector2.UP, 5, Color("b19578"), true, -1, true)
            draw_circle(tip+Vector2.from_angle(t*10)*3, 2, Color("fff4df"))
        _:
            _spark(tip, 13, Color.WHITE)

func _vines(t: float, fade: float) -> void:
    for i in 5:
        var p := Vector2((i-2)*11, 0)
        var rise := clampf(t*2.6-i*0.13, 0, 1)
        for k in range(1, 9):
            var u := k*rise/8
            var q := Vector2((i-2)*11*(1-u*0.55)+sin(u*8+i)*5, -u*(30+9*(i%2)))
            draw_line(p,q,Color("422812",fade),6-3*u,true)
            draw_line(p,q,Color(tint,fade),3.7-2*u,true)
            if k%2 == 0 and rise>0.1:
                draw_colored_polygon(PackedVector2Array([p,q,q+Vector2(8 if k%4 else -8,-4)]),Color(tint,fade))
            p=q

func _lightning(t: float, fade: float, seed_value: float) -> void:
    # The central strike forks into the exact neighbouring hexes in the event.
    var origin := travel if stage == "splash" else Vector2(16,-128)
    var path := PackedVector2Array([origin])
    var normal := origin.normalized().orthogonal()
    for i in range(1, 16):
        var u := i/16.0
        var wobble := sin(seed_value + i*53.7 + floor(t*5)*17)
        path.append(origin*(1-u) + normal*wobble*sin(PI*u)*minf(13, origin.length()*0.13))
    path.append(Vector2.ZERO)
    var width := 1.4 if stage == "splash" else 3.0
    draw_polyline(path,Color(tint,fade*0.25),width*4,true)
    draw_polyline(path,Color(tint,fade*0.6),width*1.9,true)
    draw_polyline(path,Color(Color.WHITE,fade),width,true)

func _impact(t: float) -> void:
    var seed_value := position.x*0.73 + position.y*0.17
    var fade := (1.0-t*t) * (0.77 if stage in ["zone","splash"] else 1.0)
    var spread := 1.0-pow(1-t,3)
    var r := 4.0+25.0*spread
    var bright := tint.lightened(0.6)
    if stage=="impact": draw_arc(Vector2.ZERO, r, 0, TAU, 40, Color(tint, fade*0.75), 3.5-2*t, true)
    match spell:
        "thorn_lash", "grasping_roots", "bramble_ring", "call_grove", "reed_screen":
            _vines(t,fade)
        "spore_burst", "venom_gas", "blight", "black_sun":
            for i in 11:
                var v := Vector2.from_angle(seed_value+i*2.4)
                var p := v*r*0.75 + Vector2.UP*t*(13+i%4*6)
                draw_circle(p, (5+i%4)*spread, Color(tint,0.26*fade),true,-1,true)
                _glow(p,1.8,fade)
            if spell=="black_sun" and stage=="impact":
                draw_circle(Vector2.ZERO, r*0.8, Color("160a26",fade))
                draw_arc(Vector2.ZERO,r*0.8,t*6,t*6+5.6,36,Color(bright,fade),3,true)
        "skybreak":
            _lightning(t,fade,seed_value)
        "barb_snare","caltrops","pinning_stakes","raise_palisade":
            for i in 6:
                var p := Vector2.from_angle(i*TAU/6)*Vector2(22,9)
                var tip := p+Vector2(p.x*0.35,-26)*spread
                draw_colored_polygon(PackedVector2Array([p-Vector2(4,0),tip,p+Vector2(4,0)]), Color(tint,fade))
                draw_line(p,tip,Color(bright,fade),1.4,true)
        "deep_mire","desert_wind","tailwind","sandburst","quick_march","cut_channel","ferry_signal","repel":
            for i in 4:
                var a := seed_value+i*2.1+t*7
                var path := PackedVector2Array()
                for k in 21:
                    path.append(Vector2.from_angle(a+k*0.19)*Vector2(r,r*0.37)-Vector2(0,i*(2 if spell=="deep_mire" else 9)))
                draw_polyline(path,Color(tint,fade),1.8,true)
                _spark(path[-1],5,Color(bright,fade))
        "beacon_fire","fire_pots":
            for i in 12:
                var p := Vector2(sin(i*12.7+t*4)*20,-fmod(t+i*0.21,1)*42)
                _glow(p,3.8,fade)
                draw_line(p,p+Vector2(sin(i+t*13)*4,-12),Color(tint,fade),3,true)
        "scree_fall","shatterstone","sling_stone":
            for i in 9:
                var p := Vector2.from_angle(seed_value+i*2.4)*r + Vector2.UP*(85*(1-t) if spell=="scree_fall" else 45*t*(1-t))
                draw_circle(p,4*fade,tint.darkened(0.5))
                draw_circle(p+Vector2.UP,2*fade,bright)
        _:
            for i in 8:
                var v := Vector2.from_angle(i*TAU/8+t*0.8)
                _spark(v*r-Vector2(0,22*t),6,Color(bright,fade))
    _glow(Vector2.ZERO,5,fade*(1-t))

func _draw() -> void:
    if phase<=0 or phase>=1: return
    match stage:
        "charge": _sigil(phase)
        "lob","flight": _flight(phase)
        _: _impact(phase)
