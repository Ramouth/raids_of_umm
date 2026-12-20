extends RefCounted
## A tiny two-side skirmish map written to user:// for the map skirmish tests,
## after the engine's tests/fixtures/versus_map.json: a hex of open sand, West
## Hold (Cruths, faction 1) and East Hold (Symmachy, faction 3) a short ride
## apart, so the heroes meet on the first days. No guards, no mines.

const WEST := Vector2i(-3, 0)
const EAST := Vector2i(3, 0)

## Writes the map and returns its path (user://...).
static func write(dir: String, radius := 4) -> String:
	DirAccess.make_dir_recursive_absolute(dir)
	var tiles: Array = []
	for q in range(-radius, radius + 1):
		for r in range(maxi(-radius, -q - radius), mini(radius, -q + radius) + 1):
			tiles.append({"q": q, "r": r, "terrain": "sand", "passable": true, "moveCost": 1.0, "variant": 0})
	var map := {
		"version": 1, "name": "Versus Fixture", "radius": radius,
		"skirmish": {"sides": [{"start": [WEST.x, WEST.y], "roster": "cruths"}, {"start": [EAST.x, EAST.y], "roster": "symmachy"}]},
		"objects": [
			{"q": WEST.x, "r": WEST.y, "type": "town", "name": "West Hold", "factionId": 1},
			{"q": EAST.x, "r": EAST.y, "type": "town", "name": "East Hold", "factionId": 3}],
		"tiles": tiles}
	var path := dir.path_join("versus_fixture.json")
	var out := FileAccess.open(path, FileAccess.WRITE)
	out.store_string(JSON.stringify(map, "  "))
	out.close()
	return path
