configure_file(${PROJECT_SOURCE_DIR}/include/zug/version.h.in
               ${CMAKE_CURRENT_BINARY_DIR}/include/zug/version.h @ONLY)

add_library(zug_core STATIC
            core/attacks.c
            core/bitboard.c
            core/castling.c
            core/eval.c
            core/fen.c
            core/format.c
            core/hash.c
            core/legal.c
            core/move.c
            core/movegen.c
            core/perft.c
            core/position.c
            core/repetition.c
            core/search.c
            core/search_iterative.c
            core/time.c
            core/time_control.c
            core/transposition.c
            core/types.c
            core/version.c)
target_include_directories(
  zug_core
  PUBLIC ${PROJECT_SOURCE_DIR}/include
         ${CMAKE_CURRENT_BINARY_DIR}/include)
target_compile_definitions(zug_core PRIVATE _POSIX_C_SOURCE=200809L)
zug_apply_warnings(zug_core)
zug_apply_sanitizers(zug_core)

add_library(zug_protocol STATIC
            protocol/controller.c
            protocol/protocol.c)
find_package(Threads REQUIRED)
target_link_libraries(zug_protocol PUBLIC zug_core Threads::Threads)
target_include_directories(zug_protocol PUBLIC ${PROJECT_SOURCE_DIR}/include)
zug_apply_warnings(zug_protocol)
zug_apply_sanitizers(zug_protocol)

install(DIRECTORY ${PROJECT_SOURCE_DIR}/include/zug/
        DESTINATION include/zug
        FILES_MATCHING PATTERN "*.h")
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/include/zug/version.h
        DESTINATION include/zug)
