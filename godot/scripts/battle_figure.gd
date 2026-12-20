extends Sprite2D
## Presentation only. Shared resources hold art, each deployed stack owns its playhead.
const Motion := preload("res://scripts/battle_motion.gd")
var motion: Motion
## Optional per-instance tuning override (empty uses Motion.active_preset).
var tuning: Dictionary = {}
var _rest: Texture2D
var _left := false
var _extent := 61.0
var _returning: Tween

func configure(id: String, portrait: Texture2D, extent: float, left: bool) -> void:
    _rest = portrait
    _left = left
    _extent = extent
    name = "Sprite"
    texture_filter = CanvasItem.TEXTURE_FILTER_LINEAR_WITH_MIPMAPS
    var motion_id: String = preload("res://scripts/battle_art.gd").ALIASES.get(id, id)
    var path := "res://themes/battle/motion/%s.tres" % motion_id
    motion = null
    if id.is_valid_filename() and not Art.has_override("unit." + id) and ResourceLoader.exists(path):
        var candidate := load(path) as Motion
        if candidate and candidate.valid():
            motion = candidate
        else:
            push_warning("Invalid battle motion for " + id)
    rest()

func rest() -> void:
    if _returning and _returning.is_valid(): _returning.kill()
    _returning = null
    flip_h = _left
    _stand(_rest)

func show_ability(id: String) -> void:
    if not motion or not motion.ability_poses.has(id): return
    var art := preload("res://scripts/battle_art.gd").sprite(motion.ability_poses[id])
    if art:
        rest()
        _stand(art)

func _stand(art: Texture2D) -> void:
    texture = art
    scale = Vector2.ONE * _extent / maxf(texture.get_width(), texture.get_height())
    position = Vector2(0, 7 - texture.get_height() * scale.y * 0.5)

func face(delta: Vector2) -> void:
    if absf(delta.x) > 0.01: flip_h = delta.x < 0

func _show_pose(index: int, shift: Vector2) -> void:
    texture = motion.pose(index)
    scale = Vector2.ONE * _extent / motion.reference_height
    var anchor: Vector2 = motion.pose_offsets.get(index, Vector2.ZERO)
    if flip_h: anchor.x *= -1
    position = Vector2(0, 7 - texture.get_height() * scale.y * 0.5) + anchor * scale + shift

func stride(phase: float) -> void:
    var clip := motion.walk
    var wrapped := fposmod(phase, 1.0)
    _show_pose(clip[mini(int(wrapped * clip.size()), clip.size()-1)], Vector2.ZERO)

func recoil(t: float) -> void:
    var clip := motion.hit
    _show_pose(clip[mini(int(t * clip.size()), clip.size()-1)], Vector2.ZERO)

## The caller releases the projectile or applies contact FX when this returns.
## Move only the figure. Badges, shadows and the hex stay planted.
func strike(delta: Vector2, shot: bool, speed: float) -> void:
    rest()
    face(delta)
    var reach := Vector2.ZERO if shot else delta * motion.melee_reach
    var ready := create_tween()
    ready.tween_method(func(t: float):
        var frame := mini(int(t * motion.contact), motion.contact - 1)
        _show_pose(motion.attack[frame], reach * t * t * t),
        0.0, 1.0, motion.windup_seconds(speed, tuning))
    await ready.finished
    _show_pose(motion.attack[motion.contact], reach)
    _returning = create_tween()
    _returning.tween_method(func(t: float):
        var frame := motion.contact + int(t * (motion.attack.size() - motion.contact))
        _show_pose(motion.attack[mini(frame, motion.attack.size()-1)], reach * (1.0 - t*t)),
        0.0, 1.0, motion.recovery_seconds(speed, tuning))
    _returning.tween_callback(func():
        _returning = null
        rest())
