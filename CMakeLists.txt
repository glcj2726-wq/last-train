cmake_minimum_required(VERSION 3.20)
project(CoopDeckbuilder LANGUAGES CXX)

option(BUILD_GAME "Build the Cocos2d-x Windows application" ON)
include(CTest)

add_library(battle_core STATIC src/core/battle.cpp src/core/battle.h)
target_include_directories(battle_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(battle_core PUBLIC cxx_std_17)

add_subdirectory(src/content)

add_library(game_adventure STATIC src/adventure/raider_behavior.cpp src/adventure/raider_behavior.h
    src/adventure/enemy.cpp src/adventure/enemy.h)
target_link_libraries(game_adventure PUBLIC battle_core)

add_library(battle_session STATIC src/app/battle_session.cpp src/app/battle_session.h
    src/app/battle_inspection.cpp src/app/battle_inspection.h)
if(MSVC)
    target_compile_options(battle_session PRIVATE /utf-8)
endif()
target_link_libraries(battle_session PUBLIC game_adventure game_content)

# Chapter progression uses the session contract without Cocos.
add_library(adventure_flow STATIC src/adventure/run.cpp src/adventure/run.h)
target_link_libraries(adventure_flow PUBLIC battle_session)

add_subdirectory(src/network)

if(BUILD_TESTING)
    add_executable(session_demo tests/session_demo.cpp)
    target_link_libraries(session_demo PRIVATE battle_session)
    add_test(NAME session.demo COMMAND session_demo)

    add_executable(session_tests tests/session_tests.cpp)
    target_link_libraries(session_tests PRIVATE battle_session)
    foreach(case IN ITEMS personal_piles card_preview enemy_selection start order targeting repair delivery rematch finish_race loadouts carry retry adventure_entry)
        add_test(NAME session.${case} COMMAND session_tests ${case})
    endforeach()

    add_executable(dynamic_balance tests/dynamic_balance.cpp)
    target_link_libraries(dynamic_balance PRIVATE game_adventure game_content)

    add_executable(adventure_tests tests/adventure_tests.cpp)
    target_link_libraries(adventure_tests PRIVATE game_adventure game_content)
    foreach(case IN ITEMS threshold engineer researcher poison_cancel raider_setup coop_targets coop_repair
                          track_breaker commander commander_crossing)
        add_test(NAME adventure.${case} COMMAND adventure_tests ${case})
    endforeach()

    add_executable(adventure_flow_tests tests/run_tests.cpp)
    target_link_libraries(adventure_flow_tests PRIVATE adventure_flow)
    foreach(case IN ITEMS rewards repair restart real_battles first_aid chapter shuffled_chapter fragile_train escort preview)
        add_test(NAME adventure.flow_${case} COMMAND adventure_flow_tests ${case})
    endforeach()

    add_executable(content_tests tests/content_tests.cpp)
    target_link_libraries(content_tests PRIVATE game_content)
    foreach(case IN ITEMS engineer researcher invalid_id)
        add_test(NAME content.${case} COMMAND content_tests ${case})
    endforeach()
    add_executable(foundation_test tests/foundation_test.cpp)
    target_compile_features(foundation_test PRIVATE cxx_std_17)
    add_test(NAME foundation.cpp17 COMMAND foundation_test 17)

    add_executable(battle_tests tests/battle_tests.cpp)
    target_link_libraries(battle_tests PRIVATE battle_core)
    foreach(case IN ITEMS scenario setup instances rejection piles shields lethal replay
                          roster player_id invalid_player coop coop_privacy coop_outcomes coop_rollback
                          ability_timing ability_team ability_stop ability_rollback
                          catalyst_play catalyst_reject catalyst_limits catalyst_team catalyst_rollback)
        add_test(NAME battle.${case} COMMAND battle_tests ${case})
    endforeach()
endif()

if(BUILD_GAME)
    if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_GENERATOR_PLATFORM STREQUAL "Win32")
        message(FATAL_ERROR "Use a Visual Studio generator with -A Win32, or -DBUILD_GAME=OFF for standalone tests.")
    endif()
    enable_language(C)
    set(COCOS2DX_ROOT_PATH "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cocos2d-x")
    if(NOT EXISTS "${COCOS2DX_ROOT_PATH}/external/CMakeLists.txt")
        message(FATAL_ERROR "Missing Cocos2d-x 4.0 distribution. See scripts/prepare.ps1 in README.md.")
    endif()
    list(APPEND CMAKE_MODULE_PATH "${COCOS2DX_ROOT_PATH}/cmake/Modules")
    include(CocosBuildSet)
    add_subdirectory("${COCOS2DX_ROOT_PATH}/cocos" "${ENGINE_BINARY_PATH}/cocos/core")

    add_executable(CoopDeckbuilder WIN32
        src/app/main.cpp src/app/menu_scene.cpp src/app/battle_scene.cpp
        src/app/battle_cockpit.cpp src/app/battle_effects.cpp src/app/battle_book.cpp
        src/adventure/adventure_scene.cpp src/adventure/adventure_scene.h
        src/network/game_room.cpp src/network/lobby_scene.cpp)
    target_compile_features(CoopDeckbuilder PRIVATE cxx_std_17)
    target_link_libraries(CoopDeckbuilder PRIVATE shared_ui adventure_flow network)
    cocos_copy_target_dll(CoopDeckbuilder)

    add_library(shared_ui STATIC src/app/ui/train_stage.cpp src/app/ui/components.cpp src/app/ui/components.h)
    target_compile_features(shared_ui PUBLIC cxx_std_17)
    target_include_directories(shared_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(shared_ui PUBLIC cocos2d)
    target_compile_options(shared_ui PRIVATE /utf-8)
    set_source_files_properties(src/app/main.cpp src/app/menu_scene.cpp src/app/battle_scene.cpp
        src/app/battle_cockpit.cpp src/app/battle_effects.cpp src/app/battle_book.cpp
        src/adventure/adventure_scene.cpp
        PROPERTIES COMPILE_OPTIONS "/utf-8")
    # Network UI sources use CP936. Cocos labels consume UTF-8.
    set_source_files_properties(src/network/game_room.cpp src/network/lobby_scene.cpp
        PROPERTIES COMPILE_OPTIONS "/source-charset:.936;/execution-charset:utf-8")
    # Both executables share the configuration's output directory.
    add_custom_target(train_assets
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/train"
            "$<TARGET_FILE_DIR:CoopDeckbuilder>/Resources/train"
        VERBATIM)
    add_dependencies(CoopDeckbuilder train_assets)
    if(BUILD_TESTING)
        add_executable(UiSample WIN32 tests/ui_sample.cpp)
        target_link_libraries(UiSample PRIVATE shared_ui)
        target_compile_options(UiSample PRIVATE /utf-8)
        cocos_copy_target_dll(UiSample)

        add_executable(TrainSample WIN32 tests/train_sample.cpp)
        target_link_libraries(TrainSample PRIVATE shared_ui)
        target_compile_options(TrainSample PRIVATE /utf-8)
        cocos_copy_target_dll(TrainSample)
        add_dependencies(TrainSample train_assets)
    endif()
endif()
