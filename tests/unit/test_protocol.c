#include <stdint.h>
#include <string.h>

#include "unity.h"
#include "zug/fen.h"
#include "zug/hash.h"
#include "zug/protocol.h"

#define START_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

void setUp(void) {}
void tearDown(void) {}

static void test_parse_commands(void)
{
    ZugUciCommand command;

    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_OK, zug_uci_parse("  UCI\r\n", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_UCI, command.kind);
    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_OK, zug_uci_parse("go depth 2", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_GO_DEPTH, command.kind);
    TEST_ASSERT_EQUAL_INT(2, command.value);
    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_OK,
                      zug_uci_parse("go movetime 50", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_GO_MOVETIME, command.kind);
    TEST_ASSERT_EQUAL_INT(50, command.value);
    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_OK, zug_uci_parse("go infinite", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_GO_INFINITE, command.kind);
}

static void test_parse_time_control(void)
{
    ZugUciCommand command;

    TEST_ASSERT_EQUAL(
        ZUG_UCI_PARSE_OK,
        zug_uci_parse("go wtime 60000 btime 30000 winc 100 binc 200 "
                      "movestogo 40",
                      &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_GO_TIME, command.kind);
    TEST_ASSERT_TRUE(command.time_control.has_wtime);
    TEST_ASSERT_TRUE(command.time_control.has_btime);
    TEST_ASSERT_TRUE(command.time_control.has_winc);
    TEST_ASSERT_TRUE(command.time_control.has_binc);
    TEST_ASSERT_TRUE(command.time_control.has_movestogo);
    TEST_ASSERT_EQUAL_INT(60000, command.time_control.wtime_ms);
    TEST_ASSERT_EQUAL_INT(30000, command.time_control.btime_ms);
    TEST_ASSERT_EQUAL_INT(100, command.time_control.winc_ms);
    TEST_ASSERT_EQUAL_INT(200, command.time_control.binc_ms);
    TEST_ASSERT_EQUAL_INT(40, command.time_control.movestogo);

    TEST_ASSERT_EQUAL(
        ZUG_UCI_PARSE_OK,
        zug_uci_parse("go movestogo 0 btime 0 wtime 0", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_GO_TIME, command.kind);
    TEST_ASSERT_TRUE(command.time_control.has_movestogo);
    TEST_ASSERT_EQUAL_INT(0, command.time_control.movestogo);
    TEST_ASSERT_FALSE(command.time_control.has_winc);
    TEST_ASSERT_FALSE(command.time_control.has_binc);
}

static void test_parse_time_control_errors_and_unsupported(void)
{
    static const char *const errors[] = {
        "go wtime 100 btime 200 wtime 300",
        "go wtime -1 btime 200",
        "go wtime nope btime 200",
        "go wtime 100 btime 2147483648",
        "go wtime 100 btime",
        "go depth 2 movetime 10",
        "go depth 2 wtime 100 btime 200",
        "go movetime 10 wtime 100 btime 200",
    };
    ZugUciCommand command;

    for (size_t i = 0; i < sizeof(errors) / sizeof(errors[0]); ++i) {
        TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_ERROR,
                          zug_uci_parse(errors[i], &command));
        TEST_ASSERT_NOT_EQUAL('\0', command.error[0]);
    }

    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_OK,
                      zug_uci_parse("go wtime 100", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_GO_UNSUPPORTED, command.kind);
    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_OK,
                      zug_uci_parse("go winc 100 binc 100", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_GO_UNSUPPORTED, command.kind);
    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_OK, zug_uci_parse("go infinite", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_GO_INFINITE, command.kind);
    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_OK, zug_uci_parse("go ponder", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_GO_PONDER, command.kind);
    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_OK, zug_uci_parse("stop", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_STOP, command.kind);
}

static void test_parse_final_go_modes(void)
{
    ZugUciCommand command;

    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_OK,
                      zug_uci_parse("go nodes 1000", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_GO_NODES, command.kind);
    TEST_ASSERT_EQUAL_INT(1000, command.value);
    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_OK, zug_uci_parse("go mate 3", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_GO_MATE, command.kind);
    TEST_ASSERT_EQUAL_INT(3, command.value);
    TEST_ASSERT_EQUAL(
        ZUG_UCI_PARSE_OK,
        zug_uci_parse("go searchmoves e2e4 d2d4 depth 2", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_GO_DEPTH, command.kind);
    TEST_ASSERT_TRUE(command.has_searchmoves);
    TEST_ASSERT_EQUAL_UINT(2, command.searchmove_count);
    TEST_ASSERT_EQUAL_STRING("e2e4", command.searchmoves[0]);
    TEST_ASSERT_EQUAL_STRING("d2d4", command.searchmoves[1]);
    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_OK, zug_uci_parse("ponderhit", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_PONDERHIT, command.kind);
}

static void test_parse_position_and_option(void)
{
    ZugUciCommand command;

    TEST_ASSERT_EQUAL(
        ZUG_UCI_PARSE_OK,
        zug_uci_parse("position startpos moves e2e4 e7e5", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_POSITION, command.kind);
    TEST_ASSERT_EQUAL_INT(2, command.move_count);
    TEST_ASSERT_EQUAL_STRING("e2e4", command.moves[0]);
    TEST_ASSERT_EQUAL_STRING("e7e5", command.moves[1]);

    TEST_ASSERT_EQUAL(
        ZUG_UCI_PARSE_OK,
        zug_uci_parse("position fen " START_FEN " moves e2e4", &command));
    TEST_ASSERT_EQUAL_STRING(START_FEN, command.fen);

    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_OK,
                      zug_uci_parse("setoption name Hash value 32", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_COMMAND_SETOPTION, command.kind);
    TEST_ASSERT_EQUAL_STRING("Hash", command.option_name);
    TEST_ASSERT_EQUAL_STRING("32", command.option_value);
}

static void test_parse_errors(void)
{
    ZugUciCommand command;

    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_EMPTY, zug_uci_parse(" \r\n", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_UNKNOWN,
                      zug_uci_parse("frobnicate", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_ERROR,
                      zug_uci_parse("go depth -1", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_ERROR,
                      zug_uci_parse("position fen bad", &command));
    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_ERROR,
                      zug_uci_parse("position startpos moves", &command));
}

static void test_session_transaction_and_hash(void)
{
    ZugUciSession session;
    ZugUciCommand command;
    char error[ZUG_UCI_ERROR_SIZE];
    uint64_t start_hash;

    TEST_ASSERT_TRUE(zug_uci_session_init(&session, 1, error, sizeof(error)));
    start_hash = session.position.hash;
    TEST_ASSERT_EQUAL_UINT64(UINT64_C(0x33c0c7a783c11083), start_hash);

    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_OK,
                      zug_uci_parse("position startpos moves e2e4", &command));
    TEST_ASSERT_TRUE(zug_uci_session_apply_position(&session, &command, error,
                                                    sizeof(error)));
    TEST_ASSERT_EQUAL(session.position.hash,
                      zug_position_hash(&session.position));

    TEST_ASSERT_EQUAL(ZUG_UCI_PARSE_OK,
                      zug_uci_parse("position startpos moves e2e5", &command));
    TEST_ASSERT_FALSE(zug_uci_session_apply_position(&session, &command, error,
                                                     sizeof(error)));
    TEST_ASSERT_EQUAL_UINT64(zug_position_hash(&session.position),
                             session.position.hash);
    TEST_ASSERT_NOT_EQUAL_UINT64(start_hash, session.position.hash);

    zug_uci_session_free(&session);
}

static void test_session_resize_and_generation(void)
{
    ZugUciSession session;
    char error[ZUG_UCI_ERROR_SIZE];
    size_t old_count;
    uint8_t old_generation;

    TEST_ASSERT_TRUE(zug_uci_session_init(&session, 1, error, sizeof(error)));
    old_count = session.entry_count;
    old_generation = session.table.generation;
    TEST_ASSERT_TRUE(
        zug_uci_session_resize_hash(&session, 2, error, sizeof(error)));
    TEST_ASSERT_TRUE(session.entry_count > old_count);
    zug_uci_session_new_game(&session);
    TEST_ASSERT_EQUAL_UINT8((uint8_t)(old_generation + 1),
                            session.table.generation);
    zug_uci_session_free(&session);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_parse_commands);
    RUN_TEST(test_parse_time_control);
    RUN_TEST(test_parse_time_control_errors_and_unsupported);
    RUN_TEST(test_parse_final_go_modes);
    RUN_TEST(test_parse_position_and_option);
    RUN_TEST(test_parse_errors);
    RUN_TEST(test_session_transaction_and_hash);
    RUN_TEST(test_session_resize_and_generation);
    return UNITY_END();
}
