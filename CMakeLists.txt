cmake_minimum_required(VERSION 3.21)
project(HeroesPCPortBootstrap VERSION 0.20.0 LANGUAGES CXX)

if(NOT WIN32 OR NOT MSVC)
  message(FATAL_ERROR "This first host target requires Windows with MSVC.")
endif()
if(NOT CMAKE_CXX_COMPILER_ARCHITECTURE_ID MATCHES "^(X86|x64)$")
  message(FATAL_ERROR "Select Win32 or x64 for the Windows host.")
endif()

find_package(Git REQUIRED)
set(PORT_UPSTREAM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/upstream" CACHE PATH "Pinned read-only upstream checkout")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/upstream.lock.json" UPSTREAM_LOCK)
string(JSON EXPECTED_COMMIT GET "${UPSTREAM_LOCK}" commit)
execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${PORT_UPSTREAM_DIR}" rev-parse HEAD
  OUTPUT_VARIABLE ACTUAL_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE GIT_RESULT)
if(NOT GIT_RESULT EQUAL 0 OR NOT ACTUAL_COMMIT STREQUAL EXPECTED_COMMIT)
  message(FATAL_ERROR "Reference checkout differs from upstream.lock.json; run scripts/fetch-upstream.ps1.")
endif()
execute_process(COMMAND "${GIT_EXECUTABLE}" -c core.fsmonitor=false -c core.untrackedCache=false
  -C "${PORT_UPSTREAM_DIR}" status --porcelain
  OUTPUT_VARIABLE UPSTREAM_DIRTY RESULT_VARIABLE GIT_RESULT)
if(NOT GIT_RESULT EQUAL 0 OR NOT UPSTREAM_DIRTY STREQUAL "")
  message(FATAL_ERROR "The reference checkout must be clean; preserve any changes before continuing.")
endif()
string(JSON REFERENCE_FILE_COUNT LENGTH "${UPSTREAM_LOCK}" files)
math(EXPR REFERENCE_LAST_FILE "${REFERENCE_FILE_COUNT} - 1")
foreach(REFERENCE_FILE_INDEX RANGE ${REFERENCE_LAST_FILE})
  string(JSON REFERENCE_FILE MEMBER "${UPSTREAM_LOCK}" files ${REFERENCE_FILE_INDEX})
  string(JSON EXPECTED_HASH GET "${UPSTREAM_LOCK}" files "${REFERENCE_FILE}")
  file(READ "${PORT_UPSTREAM_DIR}/${REFERENCE_FILE}" REFERENCE_TEXT)
  string(REPLACE "\r\n" "\n" REFERENCE_TEXT "${REFERENCE_TEXT}")
  string(SHA256 ACTUAL_HASH "${REFERENCE_TEXT}")
  if(NOT ACTUAL_HASH STREQUAL EXPECTED_HASH)
    message(FATAL_ERROR "Reference source hash differs: ${REFERENCE_FILE}")
  endif()
endforeach()

add_library(heroes_math STATIC
  "${PORT_UPSTREAM_DIR}/src/game/matrix.cpp"
  host/src/math_bridge.cpp)
target_include_directories(heroes_math PUBLIC host/include "${PORT_UPSTREAM_DIR}/include")
target_compile_features(heroes_math PUBLIC cxx_std_17)

add_executable(matrix_host_tests tests/matrix_host_tests.cpp)
target_link_libraries(matrix_host_tests PRIVATE heroes_math)

add_library(heroes_resources STATIC
  "${PORT_UPSTREAM_DIR}/src/game/fn_80192CCC.cpp"
  "${PORT_UPSTREAM_DIR}/src/game/fn_80192D88.cpp"
  "${PORT_UPSTREAM_DIR}/src/game/fn_80192F38.cpp"
  host/src/resource_stream.cpp)
target_include_directories(heroes_resources PRIVATE "${PORT_UPSTREAM_DIR}/include" PUBLIC host/include)
target_compile_features(heroes_resources PUBLIC cxx_std_17)

add_executable(resource_stream_tests tests/resource_stream_tests.cpp)
target_link_libraries(resource_stream_tests PRIVATE heroes_resources)
add_executable(HeroesResourceInspect host/src/resource_inspect_main.cpp)
target_link_libraries(HeroesResourceInspect PRIVATE heroes_resources)

add_library(heroes_archives STATIC host/src/archive.cpp)
target_include_directories(heroes_archives PUBLIC host/include)
target_link_libraries(heroes_archives PUBLIC heroes_resources)
target_compile_features(heroes_archives PUBLIC cxx_std_17)
add_executable(archive_tests tests/archive_tests.cpp)
target_link_libraries(archive_tests PRIVATE heroes_archives)
add_executable(HeroesArchive host/src/archive_main.cpp)
target_link_libraries(HeroesArchive PRIVATE heroes_archives)

add_library(heroes_textures STATIC host/src/texture.cpp)
target_include_directories(heroes_textures PUBLIC host/include)
target_link_libraries(heroes_textures PUBLIC heroes_resources)
target_compile_features(heroes_textures PUBLIC cxx_std_17)
add_executable(texture_tests tests/texture_tests.cpp)
target_link_libraries(texture_tests PRIVATE heroes_textures)
add_executable(HeroesTextureDecode host/src/texture_decode_main.cpp)
target_link_libraries(HeroesTextureDecode PRIVATE heroes_textures)

add_library(heroes_models STATIC host/src/model.cpp host/src/character_hierarchy.cpp
  host/src/character_skin.cpp host/src/character_animation.cpp)
target_include_directories(heroes_models PUBLIC host/include)
target_link_libraries(heroes_models PUBLIC heroes_resources)
target_compile_features(heroes_models PUBLIC cxx_std_17)
add_executable(model_tests tests/model_tests.cpp)
target_link_libraries(model_tests PRIVATE heroes_models)
set(CHARACTER_TEST_TARGETS character_hierarchy_tests character_skin_tests character_animation_tests character_model_tests)
foreach(test_target IN LISTS CHARACTER_TEST_TARGETS)
  add_executable(${test_target} tests/${test_target}.cpp)
  target_link_libraries(${test_target} PRIVATE heroes_models)
endforeach()
add_executable(HeroesModelInspect host/src/model_inspect_main.cpp)
target_link_libraries(HeroesModelInspect PRIVATE heroes_models)

add_library(heroes_worlds STATIC host/src/world.cpp host/src/native_world.cpp)
target_include_directories(heroes_worlds PUBLIC host/include)
target_link_libraries(heroes_worlds PUBLIC heroes_models)
target_compile_features(heroes_worlds PUBLIC cxx_std_17)
add_executable(world_tests tests/world_tests.cpp)
target_link_libraries(world_tests PRIVATE heroes_worlds)
add_executable(native_world_tests tests/native_world_tests.cpp)
target_link_libraries(native_world_tests PRIVATE heroes_worlds)
add_executable(HeroesWorldInspect host/src/world_inspect_main.cpp)
target_link_libraries(HeroesWorldInspect PRIVATE heroes_worlds)

add_library(heroes_set_layouts STATIC host/src/set_layout.cpp)
target_include_directories(heroes_set_layouts PUBLIC host/include)
target_compile_features(heroes_set_layouts PUBLIC cxx_std_17)
add_executable(set_layout_tests tests/set_layout_tests.cpp)
target_link_libraries(set_layout_tests PRIVATE heroes_set_layouts)
add_executable(HeroesSetInspect host/src/set_inspect_main.cpp)
target_link_libraries(HeroesSetInspect PRIVATE heroes_set_layouts)

add_library(heroes_collisions STATIC host/src/collision.cpp)
target_include_directories(heroes_collisions PUBLIC host/include)
target_compile_features(heroes_collisions PUBLIC cxx_std_17)
target_link_libraries(heroes_collisions PUBLIC heroes_models)
add_executable(HeroesCollisionInspect host/src/collision_inspect_main.cpp)
target_link_libraries(HeroesCollisionInspect PRIVATE heroes_collisions)
add_executable(collision_tests tests/collision_tests.cpp)
target_link_libraries(collision_tests PRIVATE heroes_collisions)

add_library(heroes_collision_math STATIC host/src/collision_math_bridge.cpp)
target_include_directories(heroes_collision_math PUBLIC host/include PRIVATE "${PORT_UPSTREAM_DIR}/include")
target_compile_features(heroes_collision_math PUBLIC cxx_std_17)
target_compile_definitions(heroes_collision_math PRIVATE PORT_COLLISION_SOURCE="${PORT_UPSTREAM_DIR}/src/game/calc_colli.cpp")
add_executable(collision_math_tests tests/collision_math_tests.cpp)
target_link_libraries(collision_math_tests PRIVATE heroes_collision_math)
target_link_options(collision_math_tests PRIVATE "$<$<CONFIG:Debug>:/OPT:NOREF>")
target_link_options(collision_math_tests PRIVATE "$<$<CONFIG:Debug>:/MAP:${CMAKE_BINARY_DIR}/collision-math-debug.map>")

add_library(heroes_collision_queries STATIC host/src/collision_query.cpp)
target_include_directories(heroes_collision_queries PUBLIC host/include)
target_compile_features(heroes_collision_queries PUBLIC cxx_std_17)
target_link_libraries(heroes_collision_queries PUBLIC heroes_collisions heroes_collision_math)
add_executable(collision_query_tests tests/collision_query_tests.cpp)
target_link_libraries(collision_query_tests PRIVATE heroes_collision_queries)
target_link_options(collision_query_tests PRIVATE "$<$<CONFIG:Debug>:/OPT:NOREF>")
add_executable(HeroesCollisionQuery host/src/collision_query_main.cpp)
target_link_libraries(HeroesCollisionQuery PRIVATE heroes_collision_queries)

set(PORT_OCTREE_SOURCE "${PORT_UPSTREAM_DIR}/src/game/octree.cpp")
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  # The bridge expands decoded nodes into native pointers. Only its four
  # in-memory layout checks differ from the pinned 32-bit translation unit.
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${PORT_OCTREE_SOURCE}" "${CMAKE_CURRENT_SOURCE_DIR}/upstream.lock.json")
  file(READ "${PORT_OCTREE_SOURCE}" PORT_OCTREE_TEXT)
  set(PORT_OCTREE_TYPES OCTREE ONODE OCTREE_FILE_HEADER ColliPolyLinearListNode)
  set(PORT_OCTREE_GC_SIZES 0x18c 0x20 0x28 0x30)
  set(PORT_OCTREE_X64_SIZES 0x1c0 0x28 0x38 0x38)
  foreach(type gc_size x64_size IN ZIP_LISTS PORT_OCTREE_TYPES PORT_OCTREE_GC_SIZES PORT_OCTREE_X64_SIZES)
    set(comparison "sizeof(${type}) == ${gc_size}")
    string(FIND "${PORT_OCTREE_TEXT}" "${comparison}" position)
    if(position EQUAL -1)
      message(FATAL_ERROR "Missing pinned octree layout check: ${comparison}")
    endif()
    string(REPLACE "${comparison}" "sizeof(${type}) == ${x64_size}" PORT_OCTREE_TEXT "${PORT_OCTREE_TEXT}")
  endforeach()
  set(PORT_OCTREE_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/generated/octree.cpp")
  file(GENERATE OUTPUT "${PORT_OCTREE_SOURCE}" CONTENT "${PORT_OCTREE_TEXT}")
endif()

add_library(heroes_collision_trees STATIC host/src/collision_tree.cpp)
add_library(heroes_collision_trees_test STATIC host/src/collision_tree.cpp)
foreach(PORT_TREE_TARGET heroes_collision_trees heroes_collision_trees_test)
  target_include_directories(${PORT_TREE_TARGET} PUBLIC host/include PRIVATE "${PORT_UPSTREAM_DIR}/include")
  target_compile_features(${PORT_TREE_TARGET} PUBLIC cxx_std_17)
  target_compile_definitions(${PORT_TREE_TARGET} PRIVATE PORT_OCTREE_SOURCE="${PORT_OCTREE_SOURCE}")
  target_link_libraries(${PORT_TREE_TARGET} PUBLIC heroes_collisions)
endforeach()
target_compile_definitions(heroes_collision_trees_test PRIVATE PORT_COLLISION_TREE_TESTING)
add_executable(collision_tree_tests tests/collision_tree_tests.cpp)
target_compile_definitions(collision_tree_tests PRIVATE PORT_COLLISION_TREE_TESTING)
target_link_libraries(collision_tree_tests PRIVATE heroes_collision_trees_test)
target_link_options(collision_tree_tests PRIVATE /OPT:NOREF /INCREMENTAL:NO
  "/MAP:${CMAKE_BINARY_DIR}/collision-tree-$<CONFIG>.map")
add_executable(HeroesCollisionTreeQuery host/src/collision_tree_query_main.cpp)
target_link_libraries(HeroesCollisionTreeQuery PRIVATE heroes_collision_trees)
target_link_options(HeroesCollisionTreeQuery PRIVATE "$<$<CONFIG:Debug>:/OPT:NOREF>"
  "$<$<CONFIG:Debug>:/INCREMENTAL:NO>"
  "$<$<CONFIG:Debug>:/MAP:${CMAKE_BINARY_DIR}/production-collision-tree-Debug.map>")

add_library(heroes_input STATIC host/src/input.cpp)
target_include_directories(heroes_input PUBLIC host/include PRIVATE "${PORT_UPSTREAM_DIR}/include")
target_compile_features(heroes_input PUBLIC cxx_std_17)
target_compile_definitions(heroes_input PRIVATE PORT_PAD_CLAMP_SOURCE="${PORT_UPSTREAM_DIR}/src/dolphin/pad/Padclamp.c")
add_executable(input_tests tests/input_tests.cpp)
target_link_libraries(input_tests PRIVATE heroes_input)
target_link_options(input_tests PRIVATE /OPT:NOREF /INCREMENTAL:NO
  "/MAP:${CMAKE_BINARY_DIR}/input-$<CONFIG>.map")
add_library(heroes_xinput STATIC host/src/xinput_mapping.cpp host/src/windows_xinput.cpp)
target_include_directories(heroes_xinput PUBLIC host/include)
target_compile_features(heroes_xinput PUBLIC cxx_std_17)
target_link_libraries(heroes_xinput PUBLIC heroes_input PRIVATE xinput)
add_executable(xinput_mapping_tests tests/xinput_mapping_tests.cpp)
target_link_libraries(xinput_mapping_tests PRIVATE heroes_xinput)
add_executable(HeroesInputInspect host/src/input_inspect_main.cpp)
target_link_libraries(HeroesInputInspect PRIVATE heroes_xinput)
target_link_options(HeroesInputInspect PRIVATE "$<$<CONFIG:Debug>:/OPT:NOREF>"
  "$<$<CONFIG:Debug>:/INCREMENTAL:NO>"
  "$<$<CONFIG:Debug>:/MAP:${CMAKE_BINARY_DIR}/production-input-Debug.map>")

add_library(heroes_set_communication STATIC host/src/set_communication.cpp)
target_include_directories(heroes_set_communication PUBLIC host/include PRIVATE "${PORT_UPSTREAM_DIR}/include")
target_compile_features(heroes_set_communication PUBLIC cxx_std_17)
target_compile_definitions(heroes_set_communication PRIVATE PORT_SET_COMMUNICATION_SOURCE="${PORT_UPSTREAM_DIR}/src/game/RebuildCommunicateIdList__10TObjSetGenFUc.cpp")
add_executable(set_communication_tests tests/set_communication_tests.cpp)
target_link_libraries(set_communication_tests PRIVATE heroes_set_communication)
target_link_options(set_communication_tests PRIVATE /OPT:NOREF /INCREMENTAL:NO
  "/MAP:${CMAKE_BINARY_DIR}/set-communication-$<CONFIG>.map")
add_executable(HeroesSetCommunication host/src/set_communication_main.cpp)
target_link_libraries(HeroesSetCommunication PRIVATE heroes_set_communication heroes_set_layouts)
target_link_options(HeroesSetCommunication PRIVATE "$<$<CONFIG:Debug>:/OPT:NOREF>"
  "$<$<CONFIG:Debug>:/INCREMENTAL:NO>"
  "$<$<CONFIG:Debug>:/MAP:${CMAKE_BINARY_DIR}/production-set-communication-Debug.map>")

add_library(heroes_scenes STATIC host/src/scene.cpp host/src/image_pool.cpp)
target_include_directories(heroes_scenes PUBLIC host/include)
target_compile_features(heroes_scenes PUBLIC cxx_std_17)
add_executable(scene_tests tests/scene_tests.cpp)
target_link_libraries(scene_tests PRIVATE heroes_scenes)
add_executable(image_pool_tests tests/image_pool_tests.cpp)
target_link_libraries(image_pool_tests PRIVATE heroes_scenes)

add_library(heroes_task_services STATIC host/src/task_services.cpp)
target_include_directories(heroes_task_services PUBLIC host/include)
target_compile_features(heroes_task_services PUBLIC cxx_std_17)
target_link_libraries(heroes_task_services PRIVATE kernel32)
add_executable(task_services_tests tests/task_services_tests.cpp)
target_link_libraries(task_services_tests PRIVATE heroes_task_services)

add_library(heroes_tasks STATIC host/src/task_runtime.cpp)
target_include_directories(heroes_tasks PUBLIC host/include)
target_compile_features(heroes_tasks PUBLIC cxx_std_17)
target_link_libraries(heroes_tasks PUBLIC heroes_task_services)
add_executable(task_runtime_tests tests/task_runtime_tests.cpp)
target_link_libraries(task_runtime_tests PRIVATE heroes_tasks)
target_link_options(task_runtime_tests PRIVATE /OPT:NOREF /INCREMENTAL:NO
  "/MAP:${CMAKE_BINARY_DIR}/task-runtime-$<CONFIG>.map")
add_executable(HeroesTaskInspect host/src/task_inspect_main.cpp)
target_link_libraries(HeroesTaskInspect PRIVATE heroes_tasks)
target_link_options(HeroesTaskInspect PRIVATE /OPT:NOREF /INCREMENTAL:NO
  "/MAP:${CMAKE_BINARY_DIR}/production-task-$<CONFIG>.map")

add_library(heroes_preview_input STATIC host/src/preview_input.cpp)
target_include_directories(heroes_preview_input PUBLIC host/include)
target_compile_features(heroes_preview_input PUBLIC cxx_std_17)
add_executable(preview_input_tests tests/preview_input_tests.cpp)
target_link_libraries(preview_input_tests PRIVATE heroes_preview_input)

add_library(heroes_camera_slot STATIC host/src/camera_slot.cpp)
target_include_directories(heroes_camera_slot PUBLIC host/include)
target_compile_features(heroes_camera_slot PUBLIC cxx_std_17)
add_executable(camera_slot_tests tests/camera_slot_tests.cpp)
target_link_libraries(camera_slot_tests PRIVATE heroes_camera_slot)

add_library(heroes_set_runtime STATIC host/src/set_runtime.cpp host/src/stage_spring.cpp host/src/stage_ring.cpp host/src/stage_switch.cpp host/src/stage_goal.cpp host/src/stage_checkpoint.cpp host/src/stage_jump_panel.cpp host/src/stage_cannon.cpp host/src/stage_balloon.cpp host/src/stage_form_gate.cpp host/src/stage_breakable.cpp host/src/stage_dash_panel.cpp host/src/stage_dash_ring.cpp host/src/stage_item_box.cpp host/src/stage_signal.cpp host/src/stage_set_collision.cpp host/src/stage_object_solids.cpp host/src/stage_enemy.cpp host/src/stage_ruin.cpp)
target_include_directories(heroes_set_runtime PUBLIC host/include)
target_compile_features(heroes_set_runtime PUBLIC cxx_std_17)
target_link_libraries(heroes_set_runtime PUBLIC heroes_set_layouts heroes_set_communication heroes_tasks)
add_executable(set_runtime_tests tests/set_runtime_tests.cpp)
target_link_libraries(set_runtime_tests PRIVATE heroes_set_runtime)
target_link_options(set_runtime_tests PRIVATE /OPT:NOREF /INCREMENTAL:NO
  "/MAP:${CMAKE_BINARY_DIR}/set-runtime-$<CONFIG>.map")
add_executable(HeroesSetRuntime host/src/set_runtime_main.cpp)
target_link_libraries(HeroesSetRuntime PRIVATE heroes_set_runtime)
target_link_options(HeroesSetRuntime PRIVATE /OPT:NOREF /INCREMENTAL:NO
  "/MAP:${CMAKE_BINARY_DIR}/production-set-runtime-$<CONFIG>.map")

add_library(heroes_team_assets STATIC host/src/team_assets.cpp)
target_link_libraries(heroes_team_assets PUBLIC heroes_models heroes_archives)
add_executable(team_assets_tests tests/team_assets_tests.cpp)
target_link_libraries(team_assets_tests PRIVATE heroes_team_assets)

add_library(heroes_ccl_shapes STATIC host/src/ccl_shapes.cpp)
target_include_directories(heroes_ccl_shapes PUBLIC host/include)
target_compile_features(heroes_ccl_shapes PUBLIC cxx_std_17)
add_executable(ccl_shapes_tests tests/ccl_shapes_tests.cpp)
target_link_libraries(ccl_shapes_tests PRIVATE heroes_ccl_shapes)
add_executable(ccl_response_tests tests/ccl_response_tests.cpp)
target_link_libraries(ccl_response_tests PRIVATE heroes_ccl_shapes)

add_library(heroes_stage_runtime STATIC host/src/stage_locator.cpp host/src/stage_session.cpp
  host/src/stage_team.cpp host/src/stage_ground.cpp host/src/stage_camera.cpp host/src/stage_body.cpp host/src/stage_solids.cpp host/src/stage_ccl.cpp host/src/ccl_owner.cpp host/src/ccl_pairs.cpp host/src/ccl_engine.cpp host/src/stage_ccl_frame.cpp host/src/stage_death.cpp host/src/stage_route.cpp)
target_include_directories(heroes_stage_runtime PUBLIC host/include PRIVATE "${PORT_UPSTREAM_DIR}/include")
target_compile_features(heroes_stage_runtime PUBLIC cxx_std_17)
target_compile_definitions(heroes_stage_runtime PRIVATE
  PORT_STAGE_LOCATOR_SOURCE="${PORT_UPSTREAM_DIR}/src/game/locateTable.cpp")
target_link_libraries(heroes_stage_runtime PUBLIC heroes_set_runtime heroes_set_layouts heroes_collisions heroes_collision_math heroes_camera_slot heroes_ccl_shapes)
add_executable(stage_locator_tests tests/stage_locator_tests.cpp)
target_link_libraries(stage_locator_tests PRIVATE heroes_stage_runtime)
add_executable(stage_follow_tests tests/stage_follow_tests.cpp)
target_link_libraries(stage_follow_tests PRIVATE heroes_stage_runtime heroes_collision_queries)
add_executable(stage_team_tests tests/stage_team_tests.cpp)
target_link_libraries(stage_team_tests PRIVATE heroes_stage_runtime heroes_input)
add_executable(stage_body_tests tests/stage_body_tests.cpp)
target_link_libraries(stage_body_tests PRIVATE heroes_stage_runtime)
add_executable(set_ownership_tests tests/set_ownership_tests.cpp)
target_link_libraries(set_ownership_tests PRIVATE heroes_stage_runtime)
add_executable(ccl_pair_tests tests/ccl_pair_tests.cpp)
target_link_libraries(ccl_pair_tests PRIVATE heroes_stage_runtime)
add_executable(stage_ccl_frame_tests tests/stage_ccl_frame_tests.cpp)
target_link_libraries(stage_ccl_frame_tests PRIVATE heroes_stage_runtime)
add_executable(ccl_engine_tests tests/ccl_engine_tests.cpp)
target_link_libraries(ccl_engine_tests PRIVATE heroes_stage_runtime)
add_executable(set_factory_tests tests/set_factory_tests.cpp)
target_link_libraries(set_factory_tests PRIVATE heroes_stage_runtime)
add_executable(surface_material_tests tests/surface_material_tests.cpp)
target_link_libraries(surface_material_tests PRIVATE heroes_stage_runtime heroes_input)
add_executable(stage_ccl_tests tests/stage_ccl_tests.cpp)
target_link_libraries(stage_ccl_tests PRIVATE heroes_stage_runtime heroes_input)
add_executable(stage_solids_tests tests/stage_solids_tests.cpp)
target_link_libraries(stage_solids_tests PRIVATE heroes_stage_runtime)
target_compile_options(stage_solids_tests PRIVATE /W4 /WX /permissive- /fp:precise /utf-8)
add_executable(stage_spring_tests tests/stage_spring_tests.cpp)
target_link_libraries(stage_spring_tests PRIVATE heroes_stage_runtime heroes_input heroes_math)
add_executable(stage_ring_tests tests/stage_ring_tests.cpp)
target_link_libraries(stage_ring_tests PRIVATE heroes_stage_runtime)
add_executable(stage_goal_tests tests/stage_goal_tests.cpp)
target_link_libraries(stage_goal_tests PRIVATE heroes_stage_runtime)
add_executable(stage_checkpoint_tests tests/stage_checkpoint_tests.cpp)
add_executable(stage_jump_panel_tests tests/stage_jump_panel_tests.cpp)
target_link_libraries(stage_jump_panel_tests PRIVATE heroes_stage_runtime)
add_executable(stage_cannon_tests tests/stage_cannon_tests.cpp)
add_executable(stage_balloon_tests tests/stage_balloon_tests.cpp)
target_link_libraries(stage_balloon_tests PRIVATE heroes_stage_runtime)
add_executable(stage_form_gate_tests tests/stage_form_gate_tests.cpp)
target_link_libraries(stage_form_gate_tests PRIVATE heroes_stage_runtime heroes_input)
add_executable(stage_breakable_tests tests/stage_breakable_tests.cpp)
target_link_libraries(stage_breakable_tests PRIVATE heroes_stage_runtime)
add_executable(stage_dash_panel_tests tests/stage_dash_panel_tests.cpp)
target_link_libraries(stage_dash_panel_tests PRIVATE heroes_stage_runtime heroes_input)
add_executable(stage_dash_ring_tests tests/stage_dash_ring_tests.cpp)
target_link_libraries(stage_dash_ring_tests PRIVATE heroes_stage_runtime heroes_input)
add_executable(stage_item_box_tests tests/stage_item_box_tests.cpp)
target_link_libraries(stage_item_box_tests PRIVATE heroes_stage_runtime heroes_input)
add_executable(stage_signal_tests tests/stage_signal_tests.cpp)
target_link_libraries(stage_signal_tests PRIVATE heroes_stage_runtime heroes_input)
add_executable(stage_set_collision_tests tests/stage_set_collision_tests.cpp)
add_executable(stage_ruin_tests tests/stage_ruin_tests.cpp)
add_executable(stage_object_solids_tests tests/stage_object_solids_tests.cpp)
add_executable(stage_enemy_tests tests/stage_enemy_tests.cpp)
add_executable(stage_route_tests tests/stage_route_tests.cpp)
target_link_libraries(stage_route_tests PRIVATE heroes_stage_runtime heroes_input)
add_executable(HeroesRouteProbe host/src/route_probe_main.cpp)
target_link_libraries(HeroesRouteProbe PRIVATE heroes_stage_runtime heroes_input)
target_link_libraries(stage_enemy_tests PRIVATE heroes_stage_runtime heroes_input)
target_link_libraries(stage_object_solids_tests PRIVATE heroes_stage_runtime heroes_input)
target_link_libraries(stage_set_collision_tests PRIVATE heroes_stage_runtime heroes_input)
target_link_libraries(stage_ruin_tests PRIVATE heroes_stage_runtime heroes_input)
target_link_libraries(stage_cannon_tests PRIVATE heroes_stage_runtime heroes_input)
target_link_libraries(stage_checkpoint_tests PRIVATE heroes_stage_runtime)
add_executable(stage_switch_tests tests/stage_switch_tests.cpp)
target_link_libraries(stage_switch_tests PRIVATE heroes_stage_runtime)
add_executable(stage_ground_tests tests/stage_ground_tests.cpp)
target_link_libraries(stage_ground_tests PRIVATE heroes_stage_runtime)
add_executable(stage_camera_tests tests/stage_camera_tests.cpp)
target_link_libraries(stage_camera_tests PRIVATE heroes_stage_runtime)

add_executable(HeroesPortHost WIN32 host/src/windows_host.cpp)
target_link_libraries(HeroesPortHost PRIVATE heroes_math heroes_textures heroes_models heroes_scenes heroes_worlds heroes_collisions heroes_preview_input heroes_xinput heroes_stage_runtime heroes_team_assets d3d11 dxgi d3dcompiler user32 gdi32 shell32)

# ASan can be enabled globally or for just one configuration in a VS build.
set(PORT_ASAN_FLAG "(^|[ \t])[-/]fsanitize=address([ \t]|$)")
if(CMAKE_CXX_FLAGS MATCHES "${PORT_ASAN_FLAG}")
  set(PORT_ASAN_ENABLED 1)
else()
  set(PORT_ASAN_CONFIGS)
  foreach(PORT_CONFIG IN LISTS CMAKE_CONFIGURATION_TYPES CMAKE_BUILD_TYPE)
    string(TOUPPER "${PORT_CONFIG}" PORT_CONFIG_UPPER)
    if(CMAKE_CXX_FLAGS_${PORT_CONFIG_UPPER} MATCHES "${PORT_ASAN_FLAG}")
      list(APPEND PORT_ASAN_CONFIGS "${PORT_CONFIG}")
    endif()
  endforeach()
  if(PORT_ASAN_CONFIGS)
    list(JOIN PORT_ASAN_CONFIGS "," PORT_ASAN_CONFIGS)
    set(PORT_ASAN_ENABLED "$<CONFIG:${PORT_ASAN_CONFIGS}>")
  endif()
endif()

if(PORT_ASAN_ENABLED)
  get_filename_component(PORT_COMPILER_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
  if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(PORT_ASAN_ARCH x86_64)
    set(PORT_CLANG_TARGET x86_64-pc-windows-msvc)
  else()
    set(PORT_ASAN_ARCH i386)
    set(PORT_CLANG_TARGET i686-pc-windows-msvc)
  endif()
  if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" --target=${PORT_CLANG_TARGET} --print-runtime-dir
      OUTPUT_VARIABLE PORT_CLANG_RUNTIME_DIR OUTPUT_STRIP_TRAILING_WHITESPACE
      COMMAND_ERROR_IS_FATAL ANY)
  endif()
  find_file(PORT_ASAN_DLL NAMES clang_rt.asan_dynamic-${PORT_ASAN_ARCH}.dll
    PATHS "${PORT_CLANG_RUNTIME_DIR}" "${PORT_COMPILER_DIR}" NO_DEFAULT_PATH NO_CACHE REQUIRED)

  # All executables share a runtime directory. Stage once, including for single-target builds.
  set(PORT_RUNTIME_DIR "$<TARGET_FILE_DIR:task_services_tests>")
  add_custom_target(port_asan_runtime
    COMMAND "$<${PORT_ASAN_ENABLED}:${CMAKE_COMMAND};-E;make_directory;${PORT_RUNTIME_DIR}>"
    COMMAND "$<${PORT_ASAN_ENABLED}:${CMAKE_COMMAND};-E;copy_if_different;${PORT_ASAN_DLL};${PORT_RUNTIME_DIR}>"
    COMMAND_EXPAND_LISTS VERBATIM)
endif()
foreach(PORT_TARGET heroes_math matrix_host_tests HeroesPortHost heroes_resources resource_stream_tests HeroesResourceInspect heroes_textures texture_tests HeroesTextureDecode heroes_models model_tests HeroesModelInspect heroes_scenes scene_tests image_pool_tests heroes_archives archive_tests HeroesArchive heroes_worlds world_tests native_world_tests HeroesWorldInspect heroes_set_layouts set_layout_tests HeroesSetInspect heroes_collisions HeroesCollisionInspect collision_tests heroes_collision_math collision_math_tests heroes_collision_queries collision_query_tests HeroesCollisionQuery heroes_collision_trees heroes_collision_trees_test collision_tree_tests HeroesCollisionTreeQuery heroes_input input_tests heroes_xinput xinput_mapping_tests HeroesInputInspect heroes_set_communication set_communication_tests HeroesSetCommunication heroes_preview_input preview_input_tests heroes_camera_slot camera_slot_tests heroes_task_services task_services_tests heroes_tasks task_runtime_tests HeroesTaskInspect heroes_set_runtime set_runtime_tests HeroesSetRuntime heroes_ccl_shapes ccl_shapes_tests ccl_response_tests heroes_stage_runtime stage_locator_tests ${CHARACTER_TEST_TARGETS} heroes_team_assets team_assets_tests stage_team_tests stage_ccl_tests set_ownership_tests ccl_pair_tests ccl_engine_tests stage_ccl_frame_tests set_factory_tests surface_material_tests stage_follow_tests stage_body_tests stage_spring_tests stage_goal_tests stage_checkpoint_tests stage_jump_panel_tests stage_cannon_tests stage_balloon_tests stage_form_gate_tests stage_breakable_tests stage_dash_panel_tests stage_dash_ring_tests stage_item_box_tests stage_signal_tests stage_set_collision_tests stage_ruin_tests stage_object_solids_tests stage_enemy_tests stage_route_tests HeroesRouteProbe stage_switch_tests stage_ground_tests stage_camera_tests)
  target_compile_options(${PORT_TARGET} PRIVATE /W4 /WX /permissive- /fp:precise /utf-8)
  target_compile_definitions(${PORT_TARGET} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
  if(TARGET port_asan_runtime)
    get_target_property(PORT_TARGET_TYPE ${PORT_TARGET} TYPE)
    if(PORT_TARGET_TYPE STREQUAL "EXECUTABLE")
      add_dependencies(${PORT_TARGET} port_asan_runtime)
    endif()
  endif()
endforeach()

enable_testing()
if(TARGET port_asan_runtime)
  add_dependencies(stage_solids_tests port_asan_runtime)
endif()
add_test(NAME matrix_host_execution COMMAND matrix_host_tests)
add_test(NAME resource_stream_execution COMMAND resource_stream_tests)
add_test(NAME archive_execution COMMAND archive_tests)
add_test(NAME set_layout_execution COMMAND set_layout_tests)
add_test(NAME preview_image_pool_execution COMMAND image_pool_tests)
add_test(NAME original_collision_math_execution COMMAND collision_math_tests)
add_test(NAME host_collision_query_execution COMMAND collision_query_tests)
add_test(NAME original_pad_normalization_execution COMMAND input_tests)
add_test(NAME windows_input_mapping_execution COMMAND xinput_mapping_tests)
add_test(NAME preview_controller_execution COMMAND preview_input_tests)
add_test(NAME camera_slot_adaptation_execution COMMAND camera_slot_tests)
foreach(test_target IN LISTS CHARACTER_TEST_TARGETS)
  add_test(NAME ${test_target} COMMAND ${test_target})
endforeach()
add_test(NAME windows_task_services_execution COMMAND task_services_tests)
add_test(NAME native_task_runtime_execution COMMAND task_runtime_tests)
add_test(NAME native_set_runtime_execution COMMAND set_runtime_tests)
add_test(NAME stage_generator_execution COMMAND set_runtime_tests --generator)
add_test(NAME stage_locator_execution COMMAND stage_locator_tests)
add_test(NAME stage_team_execution COMMAND stage_team_tests)
add_test(NAME stage_ccl_team_synthetic_expectations COMMAND stage_ccl_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/form9_rotated_expectations.txt")
add_test(NAME set_ownership_synthetic_expectations COMMAND set_ownership_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/set_ownership_expectations.txt")
add_test(NAME ccl_pair_loop_synthetic_expectations COMMAND ccl_pair_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/pair_loop_expectations.txt")
add_test(NAME stage_ccl_frame_shadow_synthetic COMMAND stage_ccl_frame_tests)
add_test(NAME ccl_engine_synthetic_expectations COMMAND ccl_engine_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/pair_engine_expectations.txt")
add_test(NAME set_factory_synthetic_expectations COMMAND set_factory_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/set_factory_expectations.txt")
add_test(NAME surface_material_synthetic_expectations COMMAND surface_material_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/material_mapping_expectations.txt")
add_test(NAME stage_follow_execution COMMAND stage_follow_tests)
add_test(NAME stage_body_execution COMMAND stage_body_tests)
add_test(NAME stage_solids_execution COMMAND stage_solids_tests)
add_test(NAME stage_spring_execution COMMAND stage_spring_tests)
add_test(NAME stage_ring_execution COMMAND stage_ring_tests)
add_test(NAME stage_goal_execution COMMAND stage_goal_tests)
add_test(NAME stage_checkpoint_execution COMMAND stage_checkpoint_tests)
add_test(NAME stage_jump_panel_execution COMMAND stage_jump_panel_tests)
add_test(NAME stage_cannon_execution COMMAND stage_cannon_tests)
add_test(NAME stage_balloon_execution COMMAND stage_balloon_tests)
add_test(NAME stage_form_gate_execution COMMAND stage_form_gate_tests)
add_test(NAME stage_breakable_execution COMMAND stage_breakable_tests)
add_test(NAME stage_dash_panel_execution COMMAND stage_dash_panel_tests)
add_test(NAME stage_dash_ring_execution COMMAND stage_dash_ring_tests)
add_test(NAME stage_item_box_execution COMMAND stage_item_box_tests)
add_test(NAME stage_signal_execution COMMAND stage_signal_tests)
add_test(NAME stage_set_collision_execution COMMAND stage_set_collision_tests)
add_test(NAME stage_ruin_execution COMMAND stage_ruin_tests)
add_test(NAME stage_object_solids_execution COMMAND stage_object_solids_tests)
add_test(NAME stage_enemy_execution COMMAND stage_enemy_tests)
add_test(NAME stage_route_execution COMMAND stage_route_tests)
add_test(NAME stage_switch_execution COMMAND stage_switch_tests)
add_test(NAME stage_camera_execution COMMAND stage_camera_tests)
add_test(NAME stage_ground_execution COMMAND stage_ground_tests)
add_test(NAME original_ccl_form9_overlap_execution COMMAND ccl_shapes_tests)
add_test(NAME form9_pair_response_synthetic_expectations COMMAND ccl_response_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/form9_pair_expectations.txt" "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/hit_damage_expectations.txt")
add_test(NAME team_asset_selection COMMAND team_assets_tests)
add_test(NAME original_set_communication_execution COMMAND set_communication_tests)
add_test(NAME original_collision_tree_execution COMMAND collision_tree_tests "${CMAKE_BINARY_DIR}/synthetic-collision-tree.cl")
set_tests_properties(original_collision_tree_execution PROPERTIES FIXTURES_SETUP collision_tree_fixture)
add_test(NAME collision_decode_execution COMMAND collision_tests --write-fixture "${CMAKE_BINARY_DIR}/synthetic-collision.cl")
set_tests_properties(collision_decode_execution PROPERTIES FIXTURES_SETUP collision_fixture)
if(PORT_POWERSHELL AND NOT EXISTS "${PORT_POWERSHELL}")
  unset(PORT_POWERSHELL CACHE)
  unset(PORT_POWERSHELL)
endif()
find_program(PORT_POWERSHELL NAMES pwsh powershell REQUIRED)
add_test(NAME stage_solids_render COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/stage_solids_render.ps1" -HostPath "$<TARGET_FILE:HeroesPortHost>"
  -FixtureTool "$<TARGET_FILE:character_model_tests>" -ArchiveTool "$<TARGET_FILE:team_assets_tests>"
  -CollisionTool "$<TARGET_FILE:collision_tests>" -OutputDirectory "${CMAKE_BINARY_DIR}/solid-render-$<CONFIG>")
add_test(NAME stage_solids_concurrent_render COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/stage_solids_concurrent_render.ps1" -HostPath "$<TARGET_FILE:HeroesPortHost>"
  -FixtureTool "$<TARGET_FILE:character_model_tests>" -ArchiveTool "$<TARGET_FILE:team_assets_tests>"
  -CollisionTool "$<TARGET_FILE:collision_tests>" -OutputDirectory "${CMAKE_BINARY_DIR}/solid-concurrent-render-$<CONFIG>")
add_test(NAME stage_solids_session_execution COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/stage_solids_session.ps1" -TeamTool "$<TARGET_FILE:stage_team_tests>"
  -CollisionTool "$<TARGET_FILE:collision_tests>" -OutputDirectory "${CMAKE_BINARY_DIR}/solid-session-$<CONFIG>")
add_test(NAME team_control_stage_render COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/team_stage.ps1" -HostPath "$<TARGET_FILE:HeroesPortHost>"
  -FixtureTool "$<TARGET_FILE:character_model_tests>" -ArchiveTool "$<TARGET_FILE:team_assets_tests>"
  -CollisionTool "$<TARGET_FILE:collision_tests>")
add_test(NAME team_action_stage_render COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/team_actions.ps1" -HostPath "$<TARGET_FILE:HeroesPortHost>"
  -FixtureTool "$<TARGET_FILE:character_model_tests>" -ArchiveTool "$<TARGET_FILE:team_assets_tests>"
  -CollisionTool "$<TARGET_FILE:collision_tests>")
add_test(NAME stage_surface_render COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/stage_surfaces.ps1" -HostPath "$<TARGET_FILE:HeroesPortHost>"
  -FixtureTool "$<TARGET_FILE:character_model_tests>" -ArchiveTool "$<TARGET_FILE:team_assets_tests>"
  -CollisionTool "$<TARGET_FILE:collision_tests>" -OutputDirectory "${CMAKE_BINARY_DIR}/surface-check-$<CONFIG>")
add_test(NAME stage_spring_render COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/stage_springs.ps1" -HostPath "$<TARGET_FILE:HeroesPortHost>"
  -FixtureTool "$<TARGET_FILE:character_model_tests>" -ArchiveTool "$<TARGET_FILE:team_assets_tests>"
  -CollisionTool "$<TARGET_FILE:collision_tests>" -SpringTool "$<TARGET_FILE:stage_spring_tests>")
add_test(NAME stage_ring_render COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/stage_rings.ps1" -HostPath "$<TARGET_FILE:HeroesPortHost>"
  -FixtureTool "$<TARGET_FILE:character_model_tests>" -ArchiveTool "$<TARGET_FILE:team_assets_tests>"
  -CollisionTool "$<TARGET_FILE:collision_tests>" -RingTool "$<TARGET_FILE:stage_ring_tests>")
add_test(NAME animated_character_stage_render COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/character_stage.ps1"
  -HostPath "$<TARGET_FILE:HeroesPortHost>" -FixtureTool "$<TARGET_FILE:character_model_tests>")
add_test(NAME stage_switch_render COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/stage_switches.ps1" -HostPath "$<TARGET_FILE:HeroesPortHost>"
  -FixtureTool "$<TARGET_FILE:character_model_tests>" -ArchiveTool "$<TARGET_FILE:team_assets_tests>"
  -CollisionTool "$<TARGET_FILE:collision_tests>" -SwitchTool "$<TARGET_FILE:stage_switch_tests>")
add_test(NAME stage_follow_render COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/stage_follow.ps1" -HostPath "$<TARGET_FILE:HeroesPortHost>"
  -FixtureTool "$<TARGET_FILE:character_model_tests>" -ArchiveTool "$<TARGET_FILE:team_assets_tests>"
  -FollowTool "$<TARGET_FILE:stage_follow_tests>")
add_test(NAME native_set_runtime_cli_execution COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/set_runtime_cli.ps1"
  -InspectorPath "$<TARGET_FILE:HeroesSetRuntime>")
add_test(NAME stage_set_import_execution COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/stage_set_import.ps1"
  -InspectorPath "$<TARGET_FILE:HeroesSetRuntime>")
add_test(NAME native_task_cli_execution COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/task_inspect_cli.ps1"
  -InspectorPath "$<TARGET_FILE:HeroesTaskInspect>")
add_test(NAME stage_host_integration COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/stage_host.ps1"
  -HostPath "$<TARGET_FILE:HeroesPortHost>")
add_test(NAME preview_controller_options COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/controller_host_options.ps1"
  -HostPath "$<TARGET_FILE:HeroesPortHost>" -Fixture "${CMAKE_BINARY_DIR}/synthetic-collision.cl")
set_tests_properties(preview_controller_options PROPERTIES FIXTURES_REQUIRED collision_fixture)
add_test(NAME d3d11_controller_camera COMMAND HeroesPortHost --controller-camera-self-test
  --collision "${CMAKE_BINARY_DIR}/synthetic-collision.cl"
  --report "${CMAKE_BINARY_DIR}/controller-camera-$<CONFIG>-self-test.json"
  --capture "${CMAKE_BINARY_DIR}/controller-camera-$<CONFIG>-self-test.bmp")
set_tests_properties(d3d11_controller_camera PROPERTIES FIXTURES_REQUIRED collision_fixture)
add_test(NAME set_communication_cli_execution COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/set_communication_cli.ps1"
  -QueryTool "$<TARGET_FILE:HeroesSetCommunication>")
add_test(NAME windows_input_cli_execution COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/input_inspect_cli.ps1"
  -InspectorPath "$<TARGET_FILE:HeroesInputInspect>")
add_test(NAME collision_host_options COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/collision_host_options.ps1"
  -HostPath "$<TARGET_FILE:HeroesPortHost>" -InspectorPath "$<TARGET_FILE:HeroesCollisionInspect>"
  -Fixture "${CMAKE_BINARY_DIR}/synthetic-collision.cl")
set_tests_properties(collision_host_options PROPERTIES FIXTURES_REQUIRED collision_fixture)
add_test(NAME collision_batch_cli_execution COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/collision_batch_cli.ps1"
  -QueryTool "$<TARGET_FILE:HeroesCollisionQuery>" -Fixture "${CMAKE_BINARY_DIR}/synthetic-collision.cl")
set_tests_properties(collision_batch_cli_execution PROPERTIES FIXTURES_REQUIRED collision_fixture)
add_test(NAME collision_tree_batch_cli_execution COMMAND "${PORT_POWERSHELL}" -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/collision_tree_batch_cli.ps1"
  -QueryTool "$<TARGET_FILE:HeroesCollisionTreeQuery>" -Fixture "${CMAKE_BINARY_DIR}/synthetic-collision.cl")
set_tests_properties(collision_tree_batch_cli_execution PROPERTIES FIXTURES_REQUIRED collision_fixture)
add_test(NAME texture_decode_execution COMMAND texture_tests --write-fixture "${CMAKE_BINARY_DIR}/synthetic-texture.txd")
set_tests_properties(texture_decode_execution PROPERTIES FIXTURES_SETUP texture_fixture)
add_test(NAME model_decode_execution COMMAND model_tests --write-fixture "${CMAKE_BINARY_DIR}/synthetic-model.dff")
set_tests_properties(model_decode_execution PROPERTIES FIXTURES_SETUP model_fixture)
add_test(NAME scene_manifest_execution COMMAND scene_tests --write-fixture "${CMAKE_BINARY_DIR}/synthetic-scene.scene")
set_tests_properties(scene_manifest_execution PROPERTIES FIXTURES_SETUP scene_fixture FIXTURES_REQUIRED "model_fixture;texture_fixture")
add_test(NAME world_decode_execution COMMAND world_tests --write-fixture "${CMAKE_BINARY_DIR}/synthetic-world.bsp")
set_tests_properties(world_decode_execution PROPERTIES FIXTURES_SETUP world_fixture)
add_test(NAME native_world_decode_execution COMMAND native_world_tests --write-fixture "${CMAKE_BINARY_DIR}/synthetic-native-world.bsp")
set_tests_properties(native_world_decode_execution PROPERTIES FIXTURES_SETUP native_world_fixture)
add_test(NAME world_scene_manifest_execution COMMAND scene_tests --write-world-fixture "${CMAKE_BINARY_DIR}/synthetic-world-scene.scene")
set_tests_properties(world_scene_manifest_execution PROPERTIES FIXTURES_SETUP world_scene_fixture FIXTURES_REQUIRED "world_fixture;native_world_fixture;texture_fixture")
add_test(NAME d3d11_headless_render COMMAND HeroesPortHost --self-test
  --report "${CMAKE_BINARY_DIR}/renderer-self-test.json"
  --capture "${CMAKE_BINARY_DIR}/renderer-self-test.bmp")
add_test(NAME d3d11_texture_render COMMAND HeroesPortHost --texture-self-test
  --texture "${CMAKE_BINARY_DIR}/synthetic-texture.txd"
  --report "${CMAKE_BINARY_DIR}/texture-self-test.json"
  --capture "${CMAKE_BINARY_DIR}/texture-self-test.bmp")
set_tests_properties(d3d11_texture_render PROPERTIES FIXTURES_REQUIRED texture_fixture)
add_test(NAME d3d11_model_render COMMAND HeroesPortHost --model-self-test
  --model "${CMAKE_BINARY_DIR}/synthetic-model.dff"
  --model-textures "${CMAKE_BINARY_DIR}/synthetic-texture.txd"
  --report "${CMAKE_BINARY_DIR}/model-self-test.json"
  --capture "${CMAKE_BINARY_DIR}/model-self-test.bmp")
set_tests_properties(d3d11_model_render PROPERTIES FIXTURES_REQUIRED "model_fixture;texture_fixture")
add_test(NAME d3d11_scene_render COMMAND HeroesPortHost --scene-self-test
  --scene "${CMAKE_BINARY_DIR}/synthetic-scene.scene"
  --report "${CMAKE_BINARY_DIR}/scene-self-test.json"
  --capture "${CMAKE_BINARY_DIR}/scene-self-test.bmp")
set_tests_properties(d3d11_scene_render PROPERTIES FIXTURES_REQUIRED scene_fixture)
add_test(NAME d3d11_world_render COMMAND HeroesPortHost --world-self-test
  --world "${CMAKE_BINARY_DIR}/synthetic-world.bsp"
  --world-textures "${CMAKE_BINARY_DIR}/synthetic-texture.txd"
  --report "${CMAKE_BINARY_DIR}/world-self-test.json"
  --capture "${CMAKE_BINARY_DIR}/world-self-test.bmp")
set_tests_properties(d3d11_world_render PROPERTIES FIXTURES_REQUIRED "world_fixture;texture_fixture")
add_test(NAME d3d11_native_world_render COMMAND HeroesPortHost --world-self-test --native
  --world "${CMAKE_BINARY_DIR}/synthetic-native-world.bsp"
  --world-textures "${CMAKE_BINARY_DIR}/synthetic-texture.txd"
  --report "${CMAKE_BINARY_DIR}/native-world-self-test.json"
  --capture "${CMAKE_BINARY_DIR}/native-world-self-test.bmp")
set_tests_properties(d3d11_native_world_render PROPERTIES FIXTURES_REQUIRED "native_world_fixture;texture_fixture")
add_test(NAME d3d11_world_scene_render COMMAND HeroesPortHost --scene-self-test
  --scene "${CMAKE_BINARY_DIR}/synthetic-world-scene.scene"
  --report "${CMAKE_BINARY_DIR}/world-scene-self-test.json"
  --capture "${CMAKE_BINARY_DIR}/world-scene-self-test.bmp")
set_tests_properties(d3d11_world_scene_render PROPERTIES FIXTURES_REQUIRED world_scene_fixture)
add_test(NAME d3d11_collision_render COMMAND HeroesPortHost --collision-self-test
  --collision "${CMAKE_BINARY_DIR}/synthetic-collision.cl"
  --report "${CMAKE_BINARY_DIR}/collision-self-test.json"
  --capture "${CMAKE_BINARY_DIR}/collision-self-test.bmp")
set_tests_properties(d3d11_collision_render PROPERTIES FIXTURES_REQUIRED collision_fixture)
