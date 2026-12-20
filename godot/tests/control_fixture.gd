extends RefCounted
## A data folder for the control tests (zones, marks, conditions, slides, free
## steps, once-per-battle powers), written to user:// so it never depends on the
## class data being rewritten in data/: every staged file is copied, then two
## fixture troops, six fixture abilities and two fixture classes are added.
##   Warden (defender): Challenge (strike + mark + slowed), Fire Pots (a 3-hex
##       burning line, once per battle), Rally Blast (friends step 2, once per battle)
##   Hurler (displacer): Hurl (slide an enemy 3 hexes, once per battle), Grasping
##       Roots (immobilized, once per battle), Stun Stone (a shot that dazes)
## Roots and Stun Stone last 3 turns (the rule's default is 1) so a capture can show
## several conditions at once.

const ABILITIES := [
    {"id": "ctl_challenge", "name": "Challenge", "kind": "active", "targeting": "enemy", "attack": "strike",
     "description": "Strike an enemy and mark it: until the end of its next turn it has -2 attack against anyone but the Warden, and if it strikes someone else the Warden strikes it at once. The blow also slows it.",
     "effects": [{"type": "mark"}, {"type": "condition", "condition": "slowed"}]},
    {"id": "ctl_fire_pots", "name": "Fire Pots", "kind": "active", "targeting": "hex", "encounter": true,
     "description": "Three burning hexes in a line, for 2 rounds: an enemy entering one or starting its turn there takes 6 damage and is weakened.",
     "effects": [{"type": "zone", "zone": "fire", "shape": "line", "length": 3, "rounds": 2, "on_enter": true, "on_start": true,
                  "damage": 6, "condition": "weakened"}]},
    {"id": "ctl_rally", "name": "Rally Blast", "kind": "active", "targeting": "none", "encounter": true,
     "description": "Every friend within 4 hexes may walk up to 2 hexes at once, before the turn goes on.",
     "effects": [{"type": "free_step", "radius": 4, "distance": 2}]},
    {"id": "ctl_hurl", "name": "Hurl", "kind": "active", "targeting": "enemy", "encounter": true,
     "description": "Throw an enemy up to 3 hexes to a free hex you choose: into a fire, away from your archers.",
     "effects": [{"type": "slide", "distance": 3}]},
    {"id": "ctl_roots", "name": "Grasping Roots", "kind": "active", "targeting": "enemy", "encounter": true,
     "description": "Roots seize one enemy stack: for its next 3 turns it cannot walk (it can still strike and shoot). Never twice on the same stack.",
     "effects": [{"type": "condition", "condition": "immobilized", "rounds": 3}]},
    {"id": "ctl_stun", "name": "Stun Stone", "kind": "active", "targeting": "enemy", "attack": "shot", "range": 12,
     "description": "Sling a stone at an enemy within 12 hexes: it is dazed, and for its next 3 turns walks or strikes, not both.",
     "effects": [{"type": "condition", "condition": "dazed", "rounds": 3}]},
]

const CLASSES := [
    {"id": "ctl_warden", "faction": "cruths", "style": "defender", "name": "Warden",
     "stats": {"attack": 8, "defense": 8, "minDamage": 4, "maxDamage": 6, "hitPoints": 400, "speed": 30, "moveRange": 9},
     "tree": [{"level": 1, "abilities": ["ctl_challenge", "ctl_fire_pots", "ctl_rally"]}]},
    {"id": "ctl_hurler", "faction": "cruths", "style": "displacer", "name": "Hurler",
     "stats": {"attack": 7, "defense": 7, "minDamage": 4, "maxDamage": 6, "hitPoints": 400, "speed": 24, "moveRange": 5},
     "tree": [{"level": 1, "abilities": ["ctl_hurl", "ctl_roots", "ctl_stun"]}]},
]

## Plain troops: slow, sturdy, weak, so a fight lasts while the powers are tried.
const UNITS := [
    {"id": "ctl_foot", "name": "Painted Foot", "faction": "cruths", "tier": 1, "attack": 4, "defense": 4,
     "minDamage": 1, "maxDamage": 2, "hitPoints": 20, "speed": 4, "moveRange": 4, "shots": 0, "abilities": [], "art": "woad_runner"},
    {"id": "ctl_post", "name": "Hoplite Post", "faction": "symmachy", "tier": 1, "attack": 3, "defense": 4,
     "minDamage": 1, "maxDamage": 2, "hitPoints": 25, "speed": 2, "moveRange": 3, "shots": 0, "abilities": [], "art": "levy_spearman"},
]

## The player's army and the guards of the fixture battle.
const ARMY := [{"id": "ctl_foot", "count": 12}, {"id": "ctl_foot", "count": 12},
               {"class": "ctl_warden", "level": 1, "branches": []}, {"class": "ctl_hurler", "level": 1, "branches": []}]
const GUARDS := [{"id": "ctl_post", "count": 40}, {"id": "ctl_post", "count": 40}]

## Writes the folder and returns it (user://control_fixture/data). The fixture
## troops borrow real troop pictures (Art.override) so captures look like a battle.
static func write() -> String:
    var dir := "user://control_fixture/data"
    DirAccess.make_dir_recursive_absolute(dir)
    for file in DirAccess.get_files_at("res://content/data"):
        if not file.ends_with(".json"): continue
        var copy := FileAccess.open(dir.path_join(file), FileAccess.WRITE)
        copy.store_string(FileAccess.get_file_as_string("res://content/data/" + file))
        copy.close()
    var units: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(dir.path_join("units.json")))
    for unit in UNITS:
        var entry: Dictionary = unit.duplicate(true)
        entry.erase("art")
        entry["description"] = "A fixture troop for the control tests."
        entry["cost"] = {"Gold": 10}
        entry["weeklyGrowth"] = 10
        entry["attackType"] = "physical"
        units.units.append(entry)
        Art.override("unit." + str(unit.id), "units/%s.png" % unit.art)
    _store(dir.path_join("units.json"), units)
    var abilities: Dictionary = {"abilities": []}
    var staged: Variant = JSON.parse_string(FileAccess.get_file_as_string(dir.path_join("abilities.json")))
    if staged is Dictionary: abilities = staged
    abilities.abilities.append_array(ABILITIES.duplicate(true))
    _store(dir.path_join("abilities.json"), abilities)
    _store(dir.path_join("sc_classes.json"), {"classes": CLASSES.duplicate(true)})
    return dir

static func _store(path: String, value: Variant) -> void:
    var out := FileAccess.open(path, FileAccess.WRITE)
    out.store_string(JSON.stringify(_whole(value), " "))
    out.close()

## Godot reads every JSON number as a float and would write 4 back as 4.0, which
## the engine's loader refuses where it wants a whole number.
static func _whole(value: Variant) -> Variant:
    if value is float and value == floorf(value) and absf(value) < 1e15: return int(value)
    if value is Array: return value.map(func(item): return _whole(item))
    if value is Dictionary:
        var out := {}
        for key in value: out[key] = _whole(value[key])
        return out
    return value
