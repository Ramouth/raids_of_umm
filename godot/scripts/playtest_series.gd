extends RefCounted
## Local notebook for the matched, troop-only series. One file per attempt,
## including concessions. Opening or editing an old review never replays it.

const VERSION := "troops-v1"
var games: Array
var folder: String
var opponent: String
var history: Array[Dictionary] = []
var current: Dictionary = {}
var problem := ""
var _tactics: Dictionary
var _damage_rounds: Array[int] = []

func _init(schedule: Array, mode: String, root := "user://playtests") -> void:
    games = schedule
    opponent = mode
    folder = root.path_join(VERSION).path_join(mode)
    var err := DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(folder))
    if err != OK:
        problem = "Could not create the review folder. Check write access."
        return
    var names := DirAccess.get_files_at(folder)
    names.sort()
    for filename in names:
        if not filename.begins_with("battle-") or not filename.ends_with(".json"): continue
        var item: Variant = JSON.parse_string(FileAccess.get_file_as_string(folder.path_join(filename)))
        if item is Dictionary and item.get("version") == VERSION and item.get("mode") == mode \
                and item.get("file") == filename and item.get("battle") is Dictionary \
                and item.get("matchup") is Dictionary and item.get("tactics") is Dictionary \
                and item.get("feedback") is Dictionary and int(item.get("number", 0)) in range(1, games.size() + 1):
            history.append(item)
        else:
            problem = "Some saved battles could not be read. Their files were left untouched."

func latest(index: int) -> Dictionary:
    for i in range(history.size() - 1, -1, -1):
        if int(history[i].number) == index + 1: return history[i]
    return {}

func progress() -> Dictionary:
    var done := {}
    for entry in history:
        if entry.get("reviewed", false): done[int(entry.number) - 1] = true
    return done

func next_index() -> int:
    var done := progress()
    for i in games.size():
        if not done.has(i): return i
    return -1

func begin(index: int) -> void:
    current = {"version": VERSION, "mode": opponent, "number": index + 1,
        "matchup": games[index].duplicate(true), "reviewed": false, "feedback": {},
        "auto_used": false}
    _damage_rounds.clear()
    _tactics = {}
    for side in ["player", "enemy"]:
        _tactics[side] = {"pins": 0, "combo_hits": 0, "impacts": 0, "abilities": {}}

# Count actual attacks separately from activated powers. One attack may have
# both a positional pin and an explicit combo bonus.
func observe(events: Array, turn: int, used_auto: bool) -> void:
    if used_auto: current.auto_used = true
    for e in events:
        if e.type == "damage" and int(e.damage) > 0 and not _damage_rounds.has(turn):
            _damage_rounds.append(turn)
        if e.type not in ["attack", "ability"]: continue
        var tally: Dictionary = _tactics["player" if str(e.unit).begins_with("p") else "enemy"]
        if e.type == "ability":
            var power := str(e.get("ability_name", e.get("ability", "Power")))
            tally.abilities[power] = int(tally.abilities.get(power, 0)) + 1
        else:
            if e.get("flanked", false): tally.pins += 1
            if int(e.get("combo_pct", 0)) > 0: tally.combo_hits += 1
            if int(e.get("collision_pct", 0)) > 0: tally.impacts += 1

# Save the objective result before the player leaves the battlefield.
func finish(state: Dictionary) -> void:
    if current.has("file"): return
    var stamp := int(Time.get_unix_time_from_system() * 1000)
    while FileAccess.file_exists(folder.path_join("battle-%d.json" % stamp)): stamp += 1
    current.file = "battle-%d.json" % stamp
    current.utc = Time.get_datetime_string_from_system(true)
    current.battle = state.battle.duplicate(true)
    current.rounds = int(state.round)
    current.conceded = str(state.get("conceded", ""))
    current.tactics = _tactics
    current.rounds_with_damage = _damage_rounds.duplicate()
    history.append(current)
    _write(current.file, current)

func _write(filename: String, data: Dictionary) -> bool:
    var path := ProjectSettings.globalize_path(folder.path_join(filename))
    var temp := path + ".tmp"
    var stream := FileAccess.open(temp, FileAccess.WRITE)
    problem = "Could not save the review. Check disk space and folder permissions, then try again."
    if stream == null: return false
    stream.store_string(JSON.stringify(data, "  "))
    stream.flush()
    var err := stream.get_error()
    stream.close()
    if err != OK or DirAccess.rename_absolute(temp, path) != OK: return false
    problem = ""
    return true

func save_feedback(answers: Dictionary) -> bool:
    var updated := current.duplicate(true)
    updated.feedback = answers
    updated.reviewed = true
    if not _write(current.file, updated): return false
    current.merge(updated, true)
    return true

func export_reviews() -> String:
    if not _write("reviews.json", {"version": VERSION, "mode": opponent, "battles": history}): return ""
    return ProjectSettings.globalize_path(folder.path_join("reviews.json"))
