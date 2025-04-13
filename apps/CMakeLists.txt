add_executable(zug-perft zug-perft/main.c)
target_link_libraries(zug-perft PRIVATE zug_core)
zug_apply_warnings(zug-perft)
