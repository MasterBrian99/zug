add_executable(test_types unit/test_types.c)
target_link_libraries(test_types PRIVATE unity zug_core)
zug_apply_warnings(test_types)

add_executable(test_version unit/test_version.c)
target_link_libraries(test_version PRIVATE unity zug_core)
zug_apply_warnings(test_version)

add_test(NAME test_types COMMAND test_types)
set_tests_properties(test_types PROPERTIES LABELS unit)

add_test(NAME test_version COMMAND test_version)
set_tests_properties(test_version PROPERTIES LABELS unit)

add_executable(test_bitboard unit/test_bitboard.c)
target_link_libraries(test_bitboard PRIVATE unity zug_core)
zug_apply_warnings(test_bitboard)

add_test(NAME test_bitboard COMMAND test_bitboard)
set_tests_properties(test_bitboard PROPERTIES LABELS unit)

add_executable(test_attacks unit/test_attacks.c)
target_link_libraries(test_attacks PRIVATE unity zug_core)
zug_apply_warnings(test_attacks)

add_test(NAME test_attacks COMMAND test_attacks)
set_tests_properties(test_attacks PROPERTIES LABELS unit)

add_executable(test_hash unit/test_hash.c)
target_link_libraries(test_hash PRIVATE unity zug_core)
zug_apply_warnings(test_hash)

add_test(NAME test_hash COMMAND test_hash)
set_tests_properties(test_hash PROPERTIES LABELS unit)

add_executable(test_position unit/test_position.c)
target_link_libraries(test_position PRIVATE unity zug_core)
zug_apply_warnings(test_position)

add_test(NAME test_position COMMAND test_position)
set_tests_properties(test_position PROPERTIES LABELS unit)

add_executable(test_fen unit/test_fen.c)
target_link_libraries(test_fen PRIVATE unity zug_core)
zug_apply_warnings(test_fen)

add_test(NAME test_fen COMMAND test_fen)
set_tests_properties(test_fen PROPERTIES LABELS unit)
