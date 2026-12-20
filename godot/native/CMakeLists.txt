cmake_minimum_required(VERSION 3.22)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
project(umm_godot_combat LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
include(FetchContent)

# Pin bindings to Godot 4.5's stable API, also supported by the 4.7 runtime.
set(GODOTCPP_BUILD_PROFILE "${CMAKE_CURRENT_SOURCE_DIR}/build_profile.json" CACHE FILEPATH "" FORCE)
set(GODOTCPP_TARGET template_debug CACHE STRING "" FORCE)
set(GODOTCPP_DISABLE_EXCEPTIONS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(godot_cpp
    URL https://codeload.github.com/godotengine/godot-cpp/tar.gz/e83fd0904c13356ed1d4c3d09f8bb9132bdc6b77
    URL_HASH SHA256=d4c03daf46c8bef4544614182b0762c3e32789151c7f8f44e8eb2053d5cddeba)
FetchContent_Declare(json
    URL https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.11.3
    URL_HASH SHA256=0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406)
FetchContent_MakeAvailable(godot_cpp json)

get_filename_component(UMM_ROOT "../.." ABSOLUTE)
add_library(umm_combat_core STATIC
    "${UMM_ROOT}/src/combat/CombatEngine.cpp"
    "${UMM_ROOT}/src/combat/Ability.cpp"
    "${UMM_ROOT}/src/combat/ArmySpec.cpp"
    "${UMM_ROOT}/src/combat/Skirmish.cpp"
    "${UMM_ROOT}/src/combat/BattleLab.cpp"
    "${UMM_ROOT}/src/combat/CombatAI.cpp"
    "${UMM_ROOT}/src/combat/CombatLayout.cpp"
    "${UMM_ROOT}/src/combat/CombatTips.cpp"
    "${UMM_ROOT}/src/core/ResourceManager.cpp"
    "${UMM_ROOT}/src/core/TurnManager.cpp"
    "${UMM_ROOT}/src/hero/Hero.cpp"
    "${UMM_ROOT}/src/hex/HexGrid.cpp"
    "${UMM_ROOT}/src/world/WorldMap.cpp"
    "${UMM_ROOT}/src/world/WorldDef.cpp"
    "${UMM_ROOT}/src/adventure/AdventureSession.cpp"
    "${UMM_ROOT}/src/adventure/Scenario.cpp"
    "${UMM_ROOT}/src/adventure/Condition.cpp"
    "${UMM_ROOT}/src/adventure/Rivals.cpp"
    "${UMM_ROOT}/src/adventure/SideAI.cpp"
    "${UMM_ROOT}/src/adventure/Specials.cpp"
    "${UMM_ROOT}/src/adventure/SessionSave.cpp"
    "${UMM_ROOT}/src/adventure/CampaignState.cpp"
    "${UMM_ROOT}/src/adventure/StoryObjectives.cpp"
    combat_session.cpp
    adventure_bridge.cpp)
target_include_directories(umm_combat_core PUBLIC "${UMM_ROOT}/src" "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(umm_combat_core PUBLIC nlohmann_json::nlohmann_json)
target_compile_options(umm_combat_core PRIVATE -Wall -Wextra -Wpedantic)

add_library(umm_combat SHARED register_types.cpp)
target_link_libraries(umm_combat PRIVATE umm_combat_core godot::cpp)
set_target_properties(umm_combat PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../bin"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../bin")

enable_testing()
add_executable(combat_bridge_tests tests.cpp)
target_link_libraries(combat_bridge_tests PRIVATE umm_combat_core)
add_test(NAME combat_bridge COMMAND combat_bridge_tests "${UMM_ROOT}/data" $<TARGET_FILE:demo_bot>)
add_executable(combat_regression_tests
    "${UMM_ROOT}/tests/main.cpp" "${UMM_ROOT}/tests/test_combat.cpp")
target_include_directories(combat_regression_tests PRIVATE "${UMM_ROOT}/tests")
target_compile_definitions(combat_regression_tests PRIVATE COMBAT_ENGINE_IMPL)
target_link_libraries(combat_regression_tests PRIVATE umm_combat_core)
add_test(NAME combat_regression COMMAND combat_regression_tests)

# The balance bench plays thousands of battles per number it prints: it compiles
# its own optimised copy of the combat rules (the same sources, about seven
# times faster than the debug core; the results are identical).
add_executable(battle_sim battle_sim.cpp combat_session.cpp
    "${UMM_ROOT}/src/combat/CombatEngine.cpp"
    "${UMM_ROOT}/src/combat/Ability.cpp"
    "${UMM_ROOT}/src/combat/ArmySpec.cpp"
    "${UMM_ROOT}/src/combat/Skirmish.cpp"
    "${UMM_ROOT}/src/combat/BattleLab.cpp"
    "${UMM_ROOT}/src/combat/CombatAI.cpp"
    "${UMM_ROOT}/src/combat/CombatLayout.cpp"
    "${UMM_ROOT}/src/combat/CombatTips.cpp"
    "${UMM_ROOT}/src/core/ResourceManager.cpp"
    "${UMM_ROOT}/src/world/WorldDef.cpp"
    "${UMM_ROOT}/src/hero/Hero.cpp")
target_include_directories(battle_sim PRIVATE "${UMM_ROOT}/src" "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(battle_sim PRIVATE nlohmann_json::nlohmann_json)
target_compile_options(battle_sim PRIVATE -O2)

add_executable(demo_bot demo_bot.cpp)
target_link_libraries(demo_bot PRIVATE umm_combat_core)

# The map skirmish's balance bench: SideAI against itself (see skirmish_sim.cpp).
# Like battle_sim it compiles its own optimised copy of the rules.
add_executable(skirmish_sim skirmish_sim.cpp
    "${UMM_ROOT}/src/combat/CombatEngine.cpp"
    "${UMM_ROOT}/src/combat/Ability.cpp"
    "${UMM_ROOT}/src/combat/ArmySpec.cpp"
    "${UMM_ROOT}/src/combat/Skirmish.cpp"
    "${UMM_ROOT}/src/combat/BattleLab.cpp"
    "${UMM_ROOT}/src/combat/CombatAI.cpp"
    "${UMM_ROOT}/src/combat/CombatLayout.cpp"
    "${UMM_ROOT}/src/combat/CombatTips.cpp"
    "${UMM_ROOT}/src/core/ResourceManager.cpp"
    "${UMM_ROOT}/src/core/TurnManager.cpp"
    "${UMM_ROOT}/src/hero/Hero.cpp"
    "${UMM_ROOT}/src/hex/HexGrid.cpp"
    "${UMM_ROOT}/src/world/WorldMap.cpp"
    "${UMM_ROOT}/src/world/WorldDef.cpp"
    "${UMM_ROOT}/src/adventure/AdventureSession.cpp"
    "${UMM_ROOT}/src/adventure/Scenario.cpp"
    "${UMM_ROOT}/src/adventure/Condition.cpp"
    "${UMM_ROOT}/src/adventure/Rivals.cpp"
    "${UMM_ROOT}/src/adventure/SideAI.cpp"
    "${UMM_ROOT}/src/adventure/Specials.cpp"
    "${UMM_ROOT}/src/adventure/SessionSave.cpp"
    "${UMM_ROOT}/src/adventure/CampaignState.cpp"
    "${UMM_ROOT}/src/adventure/StoryObjectives.cpp")
target_include_directories(skirmish_sim PRIVATE "${UMM_ROOT}/src" "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(skirmish_sim PRIVATE nlohmann_json::nlohmann_json)
target_compile_options(skirmish_sim PRIVATE -O2)

# Adventure regressions use the same native core as the playable Godot demo.
add_executable(adventure_regression_tests
    "${UMM_ROOT}/tests/main.cpp"
    "${UMM_ROOT}/tests/test_adventure_session.cpp"
    "${UMM_ROOT}/tests/test_sides.cpp"
    "${UMM_ROOT}/tests/test_rosters.cpp"
    "${UMM_ROOT}/tests/test_adventure_sites.cpp"
    "${UMM_ROOT}/tests/test_campaign.cpp"
    "${UMM_ROOT}/tests/test_story_objectives.cpp"
    "${UMM_ROOT}/tests/test_tactics.cpp"
    "${UMM_ROOT}/tests/test_determinism.cpp"
    "${UMM_ROOT}/tests/test_town_buildings.cpp"
    "${UMM_ROOT}/tests/test_hero_equipment.cpp")
target_include_directories(adventure_regression_tests PRIVATE "${UMM_ROOT}/tests")
target_link_libraries(adventure_regression_tests PRIVATE umm_combat_core)
add_test(NAME adventure_regression COMMAND adventure_regression_tests)
set_tests_properties(adventure_regression PROPERTIES WORKING_DIRECTORY "${UMM_ROOT}")
