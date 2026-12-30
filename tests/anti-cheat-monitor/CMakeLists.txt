cmake_minimum_required(VERSION 3.15)
project(SaberTrialsAntiCheatMonitorTests LANGUAGES C)
enable_testing()
# Copy the module so that it finds this directory's g_local.h, not its neighbour.
configure_file(../../development-source/bot-roles/codemp/game/g_sabertrials_anticheat.c
  ${CMAKE_CURRENT_BINARY_DIR}/g_sabertrials_anticheat.c COPYONLY)
foreach(overlay ON OFF)
  add_executable(st-ac-input-${overlay} input.c)
  target_include_directories(st-ac-input-${overlay} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
  set_target_properties(st-ac-input-${overlay} PROPERTIES C_STANDARD 99)
  if(overlay)
    target_compile_definitions(st-ac-input-${overlay} PRIVATE ST_TEST_COMBAT_BUTTONS)
  endif()
  if(UNIX)
    target_link_libraries(st-ac-input-${overlay} PRIVATE m)
  endif()
  add_test(NAME ac-input-${overlay} COMMAND st-ac-input-${overlay})
endforeach()
