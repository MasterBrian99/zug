add_executable(zug zug/main.c)
target_link_libraries(zug PRIVATE zug_protocol)
target_compile_definitions(zug PRIVATE _POSIX_C_SOURCE=200809L)
zug_apply_warnings(zug)
zug_apply_sanitizers(zug)

add_executable(zug-bench zug-bench/main.c)
target_link_libraries(zug-bench PRIVATE zug_core)
zug_apply_warnings(zug-bench)
zug_apply_sanitizers(zug-bench)

add_executable(zug-dump zug-dump/main.c)
target_link_libraries(zug-dump PRIVATE zug_core)
zug_apply_warnings(zug-dump)
zug_apply_sanitizers(zug-dump)

add_executable(zug-perft zug-perft/main.c)
target_link_libraries(zug-perft PRIVATE zug_core)
zug_apply_warnings(zug-perft)
zug_apply_sanitizers(zug-perft)

add_executable(zug-eval zug-eval/main.c)
target_link_libraries(zug-eval PRIVATE zug_core)
zug_apply_warnings(zug-eval)
zug_apply_sanitizers(zug-eval)

add_executable(zug-replay zug-replay/main.c)
target_link_libraries(zug-replay PRIVATE zug_core)
zug_apply_warnings(zug-replay)
zug_apply_sanitizers(zug-replay)

add_executable(zug-cli zug-cli/main.c)
target_link_libraries(zug-cli PRIVATE zug_core)
target_compile_definitions(zug-cli PRIVATE _POSIX_C_SOURCE=200809L)
zug_apply_warnings(zug-cli)
zug_apply_sanitizers(zug-cli)

add_executable(zug-selfplay zug-selfplay/main.c)
target_link_libraries(zug-selfplay PRIVATE zug_core)
zug_apply_warnings(zug-selfplay)
zug_apply_sanitizers(zug-selfplay)

add_executable(zugd zugd/main.c)
target_link_libraries(zugd PRIVATE zug_protocol Threads::Threads)
target_compile_definitions(zugd PRIVATE _POSIX_C_SOURCE=200809L)
zug_apply_warnings(zugd)
zug_apply_sanitizers(zugd)

install(TARGETS zug zug-bench zug-dump zug-perft zug-eval zug-replay zug-cli
                zug-selfplay zugd
        RUNTIME DESTINATION bin
        ARCHIVE DESTINATION lib)
