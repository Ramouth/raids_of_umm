extends RefCounted
## Atlas regions stay in source pixels. The board and initiative cards share views
## of the same texture, including the ten playable class characters.
const SHEETS := {
    "cruth_standing": [
        "woad_runner", "cruth_slinger", "painted_blade", "gododdin_rider",
        "teulu", "cruth_defender", "cruth_booster"],
    "clans": [
        "horn_call", "levy_spearman",
        "desert_archer", "armoured_warrior", "rider_archer", "rider_knight",
        "shariw_scout", "scorpion_rider", "dune_stalker", "tomb_mummy"],
    "giants": [
        "wind_djinn", "storm_caller", "pharaoh_lich", "symmachy_defender",
        "symmachy_booster", "hill_giant", "giant_slinger", "giant_mauler",
        "giant_guard", "frost_giant", "giantkin_keeper", "giantkin_breaker",
        "reed_poler", "reed_hunter", "reed_weaver", "reed_bow"],
    "brood": [
        "reed_pilot", "reedfolk_pilot", "reedfolk_weaver", "vein_grub",
        "vein_spitter", "vein_feeder", "vein_caller", "vein_hunter",
        "below_hunter", "below_caller", "skeleton_warrior", "sand_scorpion",
        "ancient_guardian", "sand_wraith", "ancient_treant", "ushari"],
    "wild": [
        "grey_wolf", "rabid_hound", "feral_dog", "brigand",
        "hale_man_at_arms", "barrow_wight", "highland_bear", "forest_troll",
        "northern_warrior", "kharim", "maerwen", "aldren",
        "drest", "boulders", "acacia", "stakes"]
}
const ALIASES := {"mummy": "tomb_mummy", "djinn": "wind_djinn", "cruth_venom_slinger": "cruth_slinger"}
const REGIONS := {
    "giants": [
        [0,0,314,311],[314,0,313,311],[627,0,313,311],[940,0,314,311],
        [0,311,314,315],[314,311,313,315],[627,311,313,315],[940,311,314,315],
        [0,626,314,314],[314,626,313,314],[627,626,313,314],[940,626,314,314],
        [0,940,314,314],[314,940,313,314],[627,940,313,314],[940,940,314,314]],
    "brood": [
        [0,0,315,312],[315,0,312,312],[627,0,309,312],[936,0,318,312],
        [0,313,314,295],[314,313,313,300],[627,313,288,300],[915,313,339,300],
        [0,614,300,297],[300,614,334,297],[634,614,305,297],[939,614,315,297],
        [0,911,309,343],[309,911,303,343],[612,911,328,343],[940,911,314,343]],
    "wild": [
        [0,0,314,314],[314,0,313,314],[627,0,317,314],[944,0,310,314],
        [0,314,300,312],[310,314,311,312],[621,314,326,312],[947,314,307,312],
        [0,626,314,316],[314,626,307,316],[621,626,310,316],[931,626,323,316],
        [0,942,310,312],[310,942,311,312],[621,949,318,305],[939,949,315,305]],
    "cruth_standing": [
        [125,7,203,430],[523,7,244,430],[994,7,232,430],[1371,0,349,437],
        [95,442,270,439],[515,442,295,439],[979,450,270,431]],
    "clans": [
        [632,310,290,311],[941,311,313,310],
        [0,621,301,317],[301,621,315,317],[618,621,309,317],[931,621,323,317],
        [0,941,300,313],[300,941,321,313],[625,941,312,313],[937,941,317,313]]
}
static var sprites := {}

static func sprite(id: String) -> Texture2D:
    id = ALIASES.get(id, id)
    if sprites.has(id): return sprites[id]
    for sheet in SHEETS:
        var index: int = SHEETS[sheet].find(id)
        if index < 0: continue
        var atlas := AtlasTexture.new()
        atlas.atlas = load("res://themes/battle/%s.png" % sheet)
        var r: Array = REGIONS[sheet][index]
        atlas.region = Rect2(r[0], r[1], r[2], r[3])
        atlas.filter_clip = true
        sprites[id] = atlas
        return atlas
    return null
