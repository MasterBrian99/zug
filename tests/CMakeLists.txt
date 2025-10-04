add_executable(test_types unit/test_types.c)
target_link_libraries(test_types PRIVATE unity zug_core)
zug_apply_warnings(test_types)
zug_apply_sanitizers(test_types)

add_executable(test_version unit/test_version.c)
target_link_libraries(test_version PRIVATE unity zug_core)
zug_apply_warnings(test_version)
zug_apply_sanitizers(test_version)

add_test(NAME test_types COMMAND test_types)
set_tests_properties(test_types PROPERTIES LABELS unit)

add_test(NAME test_version COMMAND test_version)
set_tests_properties(test_version PROPERTIES LABELS unit)

add_executable(test_bitboard unit/test_bitboard.c)
target_link_libraries(test_bitboard PRIVATE unity zug_core)
zug_apply_warnings(test_bitboard)
zug_apply_sanitizers(test_bitboard)

add_test(NAME test_bitboard COMMAND test_bitboard)
set_tests_properties(test_bitboard PROPERTIES LABELS unit)

add_executable(test_attacks unit/test_attacks.c)
target_link_libraries(test_attacks PRIVATE unity zug_core)
zug_apply_warnings(test_attacks)
zug_apply_sanitizers(test_attacks)

add_test(NAME test_attacks COMMAND test_attacks)
set_tests_properties(test_attacks PROPERTIES LABELS unit)

add_executable(test_hash unit/test_hash.c)
target_link_libraries(test_hash PRIVATE unity zug_core)
zug_apply_warnings(test_hash)
zug_apply_sanitizers(test_hash)

add_test(NAME test_hash COMMAND test_hash)
set_tests_properties(test_hash PROPERTIES LABELS unit)

add_executable(test_position unit/test_position.c)
target_link_libraries(test_position PRIVATE unity zug_core)
zug_apply_warnings(test_position)
zug_apply_sanitizers(test_position)

add_test(NAME test_position COMMAND test_position)
set_tests_properties(test_position PROPERTIES LABELS unit)

add_executable(test_format unit/test_format.c)
target_link_libraries(test_format PRIVATE unity zug_core)
zug_apply_warnings(test_format)
zug_apply_sanitizers(test_format)

add_test(NAME test_format COMMAND test_format)
set_tests_properties(test_format PROPERTIES LABELS unit)

add_executable(test_fen unit/test_fen.c)
target_link_libraries(test_fen PRIVATE unity zug_core)
zug_apply_warnings(test_fen)
zug_apply_sanitizers(test_fen)

add_test(NAME test_fen COMMAND test_fen)
set_tests_properties(test_fen PROPERTIES LABELS unit)

add_executable(test_move unit/test_move.c)
target_link_libraries(test_move PRIVATE unity zug_core)
zug_apply_warnings(test_move)
zug_apply_sanitizers(test_move)

add_executable(test_movegen unit/test_movegen.c)
target_link_libraries(test_movegen PRIVATE unity zug_core)
zug_apply_warnings(test_movegen)
zug_apply_sanitizers(test_movegen)

add_executable(test_legal unit/test_legal.c)
target_link_libraries(test_legal PRIVATE unity zug_core)
zug_apply_warnings(test_legal)
zug_apply_sanitizers(test_legal)

add_test(NAME test_move COMMAND test_move)
set_tests_properties(test_move PROPERTIES LABELS unit)

add_test(NAME test_movegen COMMAND test_movegen)
set_tests_properties(test_movegen PROPERTIES LABELS unit)

add_test(NAME test_legal COMMAND test_legal)
set_tests_properties(test_legal PROPERTIES LABELS unit)
add_executable(test_perft unit/test_perft.c)
target_link_libraries(test_perft PRIVATE unity zug_core)
zug_apply_warnings(test_perft)
zug_apply_sanitizers(test_perft)

add_test(NAME test_perft COMMAND test_perft)
set_tests_properties(test_perft PROPERTIES LABELS "unit;perft")

# Process-level integration tests (Python 3 is the declared
# development-only dependency for these). If Python 3 is missing,
# configure must fail loudly, not silently skip.
find_package(Python3 COMPONENTS Interpreter REQUIRED)

add_test(
  NAME integration_zug_perft
  COMMAND Python3::Interpreter
          ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_zug_perft.py
          $<TARGET_FILE:zug-perft>)
set_tests_properties(integration_zug_perft PROPERTIES LABELS integration)
add_executable(test_repetition unit/test_repetition.c)
target_link_libraries(test_repetition PRIVATE unity zug_core)
zug_apply_warnings(test_repetition)
zug_apply_sanitizers(test_repetition)

add_test(NAME test_repetition COMMAND test_repetition)
set_tests_properties(test_repetition PROPERTIES LABELS unit)
add_executable(test_transposition unit/test_transposition.c)
target_link_libraries(test_transposition PRIVATE unity zug_core)
zug_apply_warnings(test_transposition)
zug_apply_sanitizers(test_transposition)

add_test(NAME test_transposition COMMAND test_transposition)
set_tests_properties(test_transposition PROPERTIES LABELS unit)
add_executable(test_eval unit/test_eval.c)
target_link_libraries(test_eval PRIVATE unity zug_core)
zug_apply_warnings(test_eval)
zug_apply_sanitizers(test_eval)

add_test(NAME test_eval COMMAND test_eval)
set_tests_properties(test_eval PROPERTIES LABELS unit)
add_executable(test_search unit/test_search.c)
target_link_libraries(test_search PRIVATE unity zug_core)
target_include_directories(test_search PRIVATE ${PROJECT_SOURCE_DIR}/src/core)
zug_apply_warnings(test_search)
zug_apply_sanitizers(test_search)

add_test(NAME test_search COMMAND test_search)
set_tests_properties(test_search PROPERTIES LABELS unit)
add_executable(test_timed unit/test_timed.c)
target_link_libraries(test_timed PRIVATE unity zug_core)
target_include_directories(test_timed PRIVATE ${PROJECT_SOURCE_DIR}/src/core)
zug_apply_warnings(test_timed)
zug_apply_sanitizers(test_timed)

add_test(NAME test_timed COMMAND test_timed)
set_tests_properties(test_timed PROPERTIES LABELS unit)
add_executable(test_time_control unit/test_time_control.c)
target_link_libraries(test_time_control PRIVATE unity zug_core)
zug_apply_warnings(test_time_control)
zug_apply_sanitizers(test_time_control)

add_test(NAME test_time_control COMMAND test_time_control)
set_tests_properties(test_time_control PROPERTIES LABELS unit)
add_executable(test_protocol unit/test_protocol.c)
target_link_libraries(test_protocol PRIVATE unity zug_protocol)
zug_apply_warnings(test_protocol)
zug_apply_sanitizers(test_protocol)

add_test(NAME test_protocol COMMAND test_protocol)
set_tests_properties(test_protocol PROPERTIES LABELS unit)
add_test(
  NAME integration_zug
  COMMAND Python3::Interpreter
          ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_zug.py
          $<TARGET_FILE:zug>)
set_tests_properties(integration_zug PROPERTIES LABELS integration)
add_test(
  NAME integration_zug_bench
  COMMAND Python3::Interpreter
          ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_zug_bench.py
          $<TARGET_FILE:zug-bench>)
set_tests_properties(integration_zug_bench PROPERTIES LABELS integration)
add_test(
  NAME integration_zug_dump
  COMMAND Python3::Interpreter
          ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_zug_dump.py
          $<TARGET_FILE:zug-dump>)
set_tests_properties(integration_zug_dump PROPERTIES LABELS integration)
add_test(
  NAME integration_zug_eval
  COMMAND Python3::Interpreter
          ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_zug_eval.py
          $<TARGET_FILE:zug-eval>)
set_tests_properties(integration_zug_eval PROPERTIES LABELS integration)
add_test(
  NAME integration_zug_cli
  COMMAND Python3::Interpreter
          ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_zug_cli.py
          $<TARGET_FILE:zug-cli>)
set_tests_properties(integration_zug_cli PROPERTIES LABELS integration)
add_test(
  NAME integration_zug_replay
  COMMAND Python3::Interpreter
          ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_zug_replay.py
          $<TARGET_FILE:zug-replay>)
set_tests_properties(integration_zug_replay PROPERTIES LABELS integration)
add_test(
  NAME integration_zug_selfplay
  COMMAND Python3::Interpreter
          ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_zug_selfplay.py
          $<TARGET_FILE:zug-selfplay>)
set_tests_properties(integration_zug_selfplay PROPERTIES LABELS integration)
add_test(
  NAME integration_zugd
  COMMAND Python3::Interpreter
          ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_zugd.py
          $<TARGET_FILE:zugd>)
set_tests_properties(integration_zugd PROPERTIES LABELS integration)
add_test(
  NAME integration_zugd
  COMMAND Python3::Interpreter
          ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_zugd.py
          $<TARGET_FILE:zugd>)
set_tests_properties(integration_zugd PROPERTIES LABELS integration)
