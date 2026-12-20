extends SceneTree
## Scripted examples of the board's live event renderer, with deterministic timing.
## --fixed-fps 30 --write-movie /tmp/spells.avi --script res://tests/spell_capture.gd
const Board := preload("res://scripts/combat_board.gd")
const Spell := preload("res://scripts/spell_fx.gd")
var board := Board.new()
var speed := 1.2
var snapshots := ""
var seen := {}
var failures := 0

func _initialize() -> void:
    _run.call_deferred()

func _effect(node: Node) -> void:
    if node is Spell:
        seen[node.stage] = true
        if not snapshots.is_empty() and node.stage in ["impact","flight","lob","zone"]:
            _snapshot(node)

func _snapshot(fx: Node2D) -> void:
    var threshold := 0.72 if fx.stage in ["flight","lob"] else 0.42
    while is_instance_valid(fx) and fx.phase < threshold: await process_frame
    if not is_instance_valid(fx): return
    var path := snapshots.path_join("%s-%s.png" % [fx.spell,fx.stage])
    await RenderingServer.frame_post_draw
    root.get_texture().get_image().save_png(path)

func _run() -> void:
    if DisplayServer.get_name()=="headless": speed=0.1
    elif not OS.get_cmdline_user_args().is_empty(): snapshots=OS.get_cmdline_user_args()[0]
    root.mode = Window.MODE_WINDOWED
    root.content_scale_aspect = Window.CONTENT_SCALE_ASPECT_KEEP
    root.size=Vector2i(1280,800)
    root.add_child(board)
    board.size=board.natural_size()
    board.scale=Vector2.ONE*minf(1280.0/board.size.x,800.0/board.size.y)
    board.position=(Vector2(1280,800)-board.size*board.scale)*0.5 + Vector2(8, -8)
    board.child_entered_tree.connect(_effect)
    var units := []
    for spec in [["below_caller",2,1],["vein_caller",1,1],["storm_caller",2,2],
            ["giant_guard",6,-1],["wind_djinn",7,-2],["pharaoh_lich",6,0],["reedfolk_weaver",7,0]]:
        units.append({"id":spec[0],"key":spec[0],"cell":[spec[1],spec[2]],"count":4,
            "player":spec[1]<5,"hp":80,"unit_hp":20})
    var state := {"units":units,"active":"","skirmish":{}}
    for spec in [["below_caller","thorn_lash","giant_guard","shot"],
            ["vein_caller","spore_burst","giant_guard","lob"],
            ["wind_djinn","sandburst","below_caller","lob"],
            ["storm_caller","skybreak","giant_guard","lob"],
            ["reedfolk_weaver","deep_mire","storm_caller","mire"],
            ["below_caller","blight","giant_guard","blight"],
            ["pharaoh_lich","black_sun","below_caller","lob"]]:
        seen.clear()
        state.active=spec[0]
        board.sync(state)
        await create_timer(0.23*speed).timeout
        var actor: Node2D=board.actors[spec[0]]
        var start := actor.position
        var cell: Array=units.filter(func(u): return u.id==spec[2])[0].cell
        var cells := [cell]
        for offset in Board.EDGE_NEIGHBOURS:
            cells.append([cell[0]+offset.x,cell[1]+offset.y])
        var event := {"type":"ability","unit":spec[0],"ability":spec[1],"ability_name":str(spec[1]).capitalize(),
            "target":"","cell":cell,"success":true}
        if spec[3]=="lob":
            event.impact=cell
            event.cells=cells
            if spec[1]=="spore_burst": event.cell=cells[1]
        elif spec[3]=="shot":
            event.attack="shot"
            event.target=spec[2]
        await board.animate(event,speed)
        if spec[3]=="shot":
            await board.animate({"type":"attack","unit":spec[0],"target":spec[2],"flanked":false,"ranged":true,"ability":spec[1]},speed)
            await board.animate({"type":"status","unit":spec[2],"target":"","condition":"slowed","ability":spec[1]},speed)
        elif spec[3]!="lob":
            event.type="zone_placed"
            event.kind=spec[3]
            event.cells=[cells[2],cell,cells[5]] if spec[3]=="blight" else cells
            await board.animate(event,speed)
            event.type="zone"
            event.unit=spec[2]
            await board.animate(event,speed)
        if actor.position!=start or not seen.has("charge") or not seen.has("lob" if spec[3]=="lob" else "flight") or not seen.has("impact" if spec[3] in ["shot","lob"] else "zone"):
            push_error("Missing or displaced effect for "+spec[1])
            failures+=1
        await create_timer(0.43*speed).timeout
    for node in board.get_children():
        if node is Spell:
            push_error("Unfinished effect "+node.spell)
            failures+=1
    print("Spell animation: ", "PASS" if failures==0 else "FAIL")
    quit(0 if failures==0 else 1)
