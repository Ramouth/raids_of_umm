extends SceneTree
## Scripted visual fixture. Use --write-movie /tmp/battle.avi --fixed-fps 30
## --script res://tests/battle_art_capture.gd -- /tmp to record it.
const Board := preload("res://scripts/combat_board.gd")
var board := Board.new()

func _initialize() -> void:
    _run.call_deferred()

func _run() -> void:
    root.mode = Window.MODE_WINDOWED
    root.size = Vector2i(1280, 800)
    root.add_child(board)
    board.size = board.natural_size()
    board.scale = Vector2.ONE * 1.77
    board.position = Vector2(-14, -5)
    var units := []
    for spec in [
        ["reed_bow", 1, 0, 6], ["reed_weaver", 0, 2, 4], ["reed_pilot", 1, 3, 3],
        ["teulu", 3, 0, 4], ["gododdin_rider", 2, 2, 3], ["cruth_slinger", 2, 0, 8],
        ["storm_caller", 9, -4, 3], ["scorpion_rider", 7, -2, 5], ["tomb_mummy", 6, -1, 7],
        ["wind_djinn", 8, -1, 3], ["pharaoh_lich", 10, -3, 1], ["frost_giant", 6, 1, 2]]:
        units.append({"id":spec[0], "key":spec[0], "cell":[spec[1],spec[2]], "count":spec[3],
            "player":spec[1]<5, "hp":spec[3]*20, "unit_hp":20})
    var snapshot := {"units": units, "active":"pharaoh_lich", "skirmish":{},
        "obstacles":[{"kind":"tree","cell":[4,-2]}, {"kind":"tree","cell":[8,0]}]}
    board.sync(snapshot)
    await create_timer(0.55).timeout
    var cells := [[3,0],[4,0],[3,1],[2,1],[3,-1],[2,0],[4,-1]]
    await board.animate({"type":"ability", "unit":"pharaoh_lich","target":"teulu",
        "ability":"black_sun","ability_name":"Black Sun","impact":[3,0],"cell":[3,0],
        "cells":cells,"success":true}, 2.2)
    snapshot.zones = [{"kind":"death_cloud","cells":cells,"rounds_left":2}]
    snapshot.active = "reed_bow"
    board.sync(snapshot)
    await create_timer(0.8).timeout
    if not OS.get_cmdline_user_args().is_empty():
        root.get_texture().get_image().save_png(OS.get_cmdline_user_args()[0].path_join("battle.png"))
    await board.animate({"type":"attack","unit":"reed_bow","target":"tomb_mummy","flanked":false,"ranged":true},1.7)
    await board.animate({"type":"damage","unit":"tomb_mummy","target":"","damage":13},1.6)
    units[8].hp -= 13
    snapshot.active = "gododdin_rider"
    board.sync(snapshot)
    await board.animate({"type":"move","unit":"gododdin_rider","target":"","path":[[3,2],[4,1],[5,0]]},2.4)
    await board.animate({"type":"attack","unit":"gododdin_rider","target":"tomb_mummy","flanked":false,"ranged":false},2.4)
    await board.animate({"type":"damage","unit":"tomb_mummy","target":"","damage":28,"kills":1},1.6)
    await create_timer(0.95).timeout
    quit()
