extends Resource
## One reusable, editor-visible description of painted poses. Indices are zero-based.
## A pose is cropped to its own bounds and planted on the figure's baseline.

## Parametric timing presets applied on top of per-unit & per-faction base timings.
## animation_speed: higher moves A->B and acts faster (travel_seconds = base / animation_speed).
## fluidity: higher cycles walk frames faster; lower gives calmer, slower feet (stride_cycle = base / fluidity).
const PRESETS := {
    "v1": {"label": "V1 · Grounded", "animation_speed": 0.88, "fluidity": 1.12, "attack_speed": 1.00, "hit_speed": 1.00},
    "v2": {"label": "V2 · Balanced", "animation_speed": 1.00, "fluidity": 1.00, "attack_speed": 1.08, "hit_speed": 1.05},
    "v3": {"label": "V3 · Snappy",   "animation_speed": 1.25, "fluidity": 0.85, "attack_speed": 1.18, "hit_speed": 1.10},
}
## Per-faction base rhythm multipliers (combined with the active preset and per-unit .tres values).
const FACTION_PROFILES := {
    "cruths":   {"animation_speed": 1.00, "fluidity": 1.00, "attack_speed": 1.00, "hit_speed": 1.00},
    "giantkin": {"animation_speed": 0.86, "fluidity": 0.82, "attack_speed": 0.88, "hit_speed": 0.90},
    "reedfolk": {"animation_speed": 1.08, "fluidity": 1.06, "attack_speed": 1.06, "hit_speed": 1.04},
    "below":    {"animation_speed": 1.02, "fluidity": 0.96, "attack_speed": 1.04, "hit_speed": 1.00},
    "symmachy": {"animation_speed": 0.96, "fluidity": 0.94, "attack_speed": 1.00, "hit_speed": 0.98},
}
const DEFAULT_PRESET := "v2"
static var active_preset := DEFAULT_PRESET
## Optional runtime multipliers (1.0 = neutral). Set via code or UMM_ANIMATION_SPEED / UMM_FLUIDITY.
static var animation_speed := 1.0
static var fluidity := 1.0

static func _static_init() -> void:
    var env := OS.get_environment("UMM_MOTION_PRESET").strip_edges().to_lower()
    if PRESETS.has(env): active_preset = env
    var spd := OS.get_environment("UMM_ANIMATION_SPEED").strip_edges()
    if spd.is_valid_float() and float(spd) > 0.0: animation_speed = float(spd)
    var fl := OS.get_environment("UMM_FLUIDITY").strip_edges()
    if fl.is_valid_float() and float(fl) > 0.0: fluidity = float(fl)

static func preset(name := "") -> Dictionary:
    var key := active_preset if name.is_empty() else name
    return PRESETS.get(key, PRESETS[DEFAULT_PRESET])

@export var faction := "cruths"
@export var sheet: Texture2D
@export var regions: Array[Rect2i] = []
@export var pose_offsets: Dictionary = {}
@export var reference_height := 280.0
@export var walk := PackedInt32Array([0,1,2,3,4,5,6,7])
## Travel time per hex at 1x speed (controls A->B speed independently of foot cadence).
@export var seconds_per_hex := 0.24
## Duration of one full walk cycle at 1x speed (controls foot cadence independently of A->B travel).
@export var walk_cycle_seconds := 0.60
@export var attack := PackedInt32Array([8,9,10,11])
@export var contact := 2
@export var windup := 0.21
@export var recovery := 0.17
@export var melee_reach := 0.36
@export var slash := true
@export_enum("arrow", "stone", "orb") var projectile := "arrow"
## Offset from the hex centre in board pixels when facing right.
@export var release := Vector2(0, -22)
## Optional battle art IDs shown only during the named powers.
@export var ability_poses: Dictionary[String, String] = {}
@export var hit := PackedInt32Array([12,13,14,15])
@export var hit_seconds := 0.30

var _poses: Array[AtlasTexture] = []

func _params(tuning: Dictionary) -> Dictionary:
    return preset() if tuning.is_empty() else tuning

func _faction_rate(key: String) -> float:
    return float(FACTION_PROFILES.get(faction, FACTION_PROFILES["cruths"]).get(key, 1.0))

func travel_seconds(speed := 1.0, tuning: Dictionary = {}) -> float:
    var p := _params(tuning)
    var rate := maxf(0.1, float(p.get("animation_speed", 1.0)) * _faction_rate("animation_speed") * animation_speed)
    return (seconds_per_hex / rate) * speed

func stride_cycle_seconds(speed := 1.0, tuning: Dictionary = {}) -> float:
    var p := _params(tuning)
    var rate := maxf(0.1, float(p.get("fluidity", 1.0)) * _faction_rate("fluidity") * fluidity)
    return (walk_cycle_seconds / rate) * speed

func stride_cycles_per_hex(tuning: Dictionary = {}) -> float:
    return travel_seconds(1.0, tuning) / stride_cycle_seconds(1.0, tuning)

func windup_seconds(speed := 1.0, tuning: Dictionary = {}) -> float:
    var p := _params(tuning)
    var rate := maxf(0.1, float(p.get("attack_speed", p.get("animation_speed", 1.0))) * _faction_rate("attack_speed") * animation_speed)
    return (windup / rate) * speed

func recovery_seconds(speed := 1.0, tuning: Dictionary = {}) -> float:
    var p := _params(tuning)
    var rate := maxf(0.1, float(p.get("attack_speed", p.get("animation_speed", 1.0))) * _faction_rate("attack_speed") * animation_speed)
    return (recovery / rate) * speed

func hit_duration(speed := 1.0, tuning: Dictionary = {}) -> float:
    var p := _params(tuning)
    var rate := maxf(0.1, float(p.get("hit_speed", p.get("animation_speed", 1.0))) * _faction_rate("hit_speed") * animation_speed)
    return (hit_seconds / rate) * speed

func valid() -> bool:
    if not sheet or reference_height <= 0 or seconds_per_hex <= 0 or walk_cycle_seconds <= 0: return false
    if contact < 1 or contact >= attack.size() or minf(windup, minf(recovery, hit_seconds)) <= 0: return false
    var bounds := Rect2i(Vector2i.ZERO, Vector2i(sheet.get_size()))
    for region in regions:
        if not region.has_area() or not bounds.encloses(region): return false
    for clip in [walk, attack, hit]:
        if clip.is_empty(): return false
        for index in clip:
            if index < 0 or index >= regions.size(): return false
    return true

func pose(index: int) -> AtlasTexture:
    if _poses.is_empty():
        for rect in regions:
            var view := AtlasTexture.new()
            view.atlas = sheet
            view.region = Rect2(rect)
            view.filter_clip = true
            _poses.append(view)
    return _poses[index]
