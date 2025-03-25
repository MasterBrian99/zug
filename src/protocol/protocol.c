#include "zug/protocol.h"

#include "protocol_internal.h"

#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "zug/fen.h"
#include "zug/hash.h"
#include "zug/legal.h"
#include "zug/move.h"

#define ZUG_UCI_LINE_SIZE 4096
#define ZUG_UCI_MAX_TOKENS 1024
#define ZUG_UCI_DEFAULT_HASH_MB 16U
#define ZUG_UCI_MIN_HASH_MB 1U
#define ZUG_UCI_MAX_HASH_MB 1024U

static void set_error(char *error, size_t error_size, const char *message)
{
    if (error != NULL && error_size > 0) {
        (void)snprintf(error, error_size, "%s", message);
    }
}

static void set_command_error(ZugUciCommand *command, const char *message)
{
    (void)snprintf(command->error, sizeof(command->error), "%s", message);
    command->kind = ZUG_UCI_COMMAND_UNKNOWN;
}

static bool token_equal(const char *left, const char *right)
{
    while (*left != '\0' && *right != '\0') {
        if (tolower((unsigned char)*left) != tolower((unsigned char)*right)) {
            return false;
        }
        ++left;
        ++right;
    }
    return *left == *right;
}

static bool parse_nonnegative(const char *text, int *value)
{
    char *end;
    long parsed;

    if (*text == '\0' || *text == '-') {
        return false;
    }
    errno = 0;
    parsed = strtol(text, &end, 10);
    if (errno == ERANGE || end == text || *end != '\0' || parsed < 0 ||
        parsed > INT_MAX) {
        return false;
    }
    *value = (int)parsed;
    return true;
}

static size_t split_tokens(char *line, char **tokens, size_t max_tokens)
{
    size_t count = 0;
    char *cursor = line;

    while (*cursor != '\0') {
        while (isspace((unsigned char)*cursor) != 0) {
            ++cursor;
        }
        if (*cursor == '\0') {
            break;
        }
        if (count == max_tokens) {
            return max_tokens + 1;
        }
        tokens[count] = cursor;
        ++count;
        while (*cursor != '\0' && isspace((unsigned char)*cursor) == 0) {
            ++cursor;
        }
        if (*cursor != '\0') {
            *cursor = '\0';
            ++cursor;
        }
    }
    return count;
}

static void parse_position(char **tokens, size_t count, ZugUciCommand *command)
{
    size_t index;

    if (count < 2) {
        set_command_error(command, "position source is missing");
        return;
    }
    if (token_equal(tokens[1], "startpos")) {
        command->position_source = ZUG_UCI_POSITION_STARTPOS;
        index = 2;
    } else if (token_equal(tokens[1], "fen")) {
        command->position_source = ZUG_UCI_POSITION_FEN;
        if (count < 8) {
            set_command_error(command, "FEN requires six fields");
            return;
        }
        command->fen[0] = '\0';
        for (size_t field = 0; field < 6; ++field) {
            if (field > 0 && strlen(command->fen) + 1 >= sizeof(command->fen)) {
                set_command_error(command, "FEN is too long");
                return;
            }
            if (field > 0) {
                (void)strncat(command->fen, " ",
                              sizeof(command->fen) - strlen(command->fen) - 1);
            }
            if (strlen(command->fen) + strlen(tokens[2 + field]) + 1 >=
                sizeof(command->fen)) {
                set_command_error(command, "FEN is too long");
                return;
            }
            (void)strncat(command->fen, tokens[2 + field],
                          sizeof(command->fen) - strlen(command->fen) - 1);
        }
        index = 8;
    } else {
        set_command_error(command, "unknown position source");
        return;
    }

    if (index < count && !token_equal(tokens[index], "moves")) {
        set_command_error(command, "expected moves");
        return;
    }
    if (index == count) {
        return;
    }
    ++index;
    if (index == count) {
        set_command_error(command, "move list is empty");
        return;
    }
    for (; index < count; ++index) {
        if (command->move_count == ZUG_UCI_MAX_MOVES ||
            strlen(tokens[index]) >= ZUG_UCI_MOVE_SIZE ||
            strlen(tokens[index]) < 4) {
            set_command_error(command, "invalid or excessive move list");
            return;
        }
        (void)memcpy(command->moves[command->move_count], tokens[index],
                     strlen(tokens[index]) + 1);
        ++command->move_count;
    }
}

static bool has_clock_field(const ZugUciTimeControl *time_control)
{
    return time_control->has_wtime || time_control->has_btime ||
           time_control->has_winc || time_control->has_binc ||
           time_control->has_movestogo;
}

static void parse_go(char **tokens, size_t count, ZugUciCommand *command)
{
    bool has_depth = false;
    bool has_movetime = false;
    bool has_nodes = false;
    bool has_mate = false;
    bool has_infinite = false;
    bool has_ponder = false;
    bool unsupported = false;
    size_t index = 1;

    while (index < count) {
        int *value = NULL;
        bool *present = NULL;
        const char *field = tokens[index];

        if (token_equal(field, "depth")) {
            value = &command->value;
            present = &has_depth;
        } else if (token_equal(field, "movetime")) {
            value = &command->value;
            present = &has_movetime;
        } else if (token_equal(field, "nodes")) {
            value = &command->value;
            present = &has_nodes;
        } else if (token_equal(field, "mate")) {
            value = &command->value;
            present = &has_mate;
        } else if (token_equal(field, "wtime")) {
            value = &command->time_control.wtime_ms;
            present = &command->time_control.has_wtime;
        } else if (token_equal(field, "btime")) {
            value = &command->time_control.btime_ms;
            present = &command->time_control.has_btime;
        } else if (token_equal(field, "winc")) {
            value = &command->time_control.winc_ms;
            present = &command->time_control.has_winc;
        } else if (token_equal(field, "binc")) {
            value = &command->time_control.binc_ms;
            present = &command->time_control.has_binc;
        } else if (token_equal(field, "movestogo")) {
            value = &command->time_control.movestogo;
            present = &command->time_control.has_movestogo;
        } else if (token_equal(field, "infinite")) {
            if (has_infinite) {
                set_command_error(command, "duplicate infinite");
                return;
            }
            has_infinite = true;
            ++index;
            continue;
        } else if (token_equal(field, "ponder")) {
            if (has_ponder) {
                set_command_error(command, "duplicate ponder");
                return;
            }
            has_ponder = true;
            ++index;
            continue;
        } else if (token_equal(field, "searchmoves")) {
            if (command->has_searchmoves || index + 1 >= count) {
                set_command_error(command, "searchmoves requires moves");
                return;
            }
            command->has_searchmoves = true;
            ++index;
            while (index < count && !token_equal(tokens[index], "depth") &&
                   !token_equal(tokens[index], "movetime") &&
                   !token_equal(tokens[index], "nodes") &&
                   !token_equal(tokens[index], "mate") &&
                   !token_equal(tokens[index], "wtime") &&
                   !token_equal(tokens[index], "btime") &&
                   !token_equal(tokens[index], "winc") &&
                   !token_equal(tokens[index], "binc") &&
                   !token_equal(tokens[index], "movestogo") &&
                   !token_equal(tokens[index], "infinite") &&
                   !token_equal(tokens[index], "ponder")) {
                if (command->searchmove_count == ZUG_UCI_MAX_MOVES ||
                    strlen(tokens[index]) >= ZUG_UCI_MOVE_SIZE ||
                    strlen(tokens[index]) < 4) {
                    set_command_error(command, "invalid searchmoves list");
                    return;
                }
                (void)memcpy(command->searchmoves[command->searchmove_count],
                             tokens[index], strlen(tokens[index]) + 1);
                ++command->searchmove_count;
                ++index;
            }
            continue;
        } else {
            unsupported = true;
            ++index;
            continue;
        }

        if (*present) {
            (void)snprintf(command->error, sizeof(command->error),
                           "duplicate %s", field);
            command->kind = ZUG_UCI_COMMAND_UNKNOWN;
            return;
        }
        if (index + 1 >= count) {
            (void)snprintf(command->error, sizeof(command->error),
                           "missing value for %s", field);
            command->kind = ZUG_UCI_COMMAND_UNKNOWN;
            return;
        }
        if (!parse_nonnegative(tokens[index + 1], value)) {
            (void)snprintf(command->error, sizeof(command->error), "invalid %s",
                           field);
            command->kind = ZUG_UCI_COMMAND_UNKNOWN;
            return;
        }
        *present = true;
        index += 2;
    }

    if ((has_depth || has_movetime || has_nodes || has_mate || has_infinite ||
         has_ponder || command->has_searchmoves) &&
        has_clock_field(&command->time_control) &&
        !(has_infinite || has_ponder)) {
        set_command_error(command, "mixed go modes");
        return;
    }
    if ((has_depth + has_movetime + has_nodes + has_mate + has_infinite) > 1 ||
        (has_ponder && (has_depth || has_movetime || has_nodes || has_mate ||
                        has_infinite || command->has_searchmoves ||
                        has_clock_field(&command->time_control)))) {
        set_command_error(command, "mixed go modes");
        return;
    }
    if (has_depth && !unsupported) {
        command->kind = ZUG_UCI_COMMAND_GO_DEPTH;
    } else if (has_movetime && !unsupported) {
        command->kind = ZUG_UCI_COMMAND_GO_MOVETIME;
    } else if (has_nodes && !unsupported) {
        command->kind = ZUG_UCI_COMMAND_GO_NODES;
    } else if (has_mate && !unsupported) {
        command->kind = ZUG_UCI_COMMAND_GO_MATE;
    } else if (has_ponder && !unsupported) {
        command->kind = ZUG_UCI_COMMAND_GO_PONDER;
    } else if ((has_infinite || command->has_searchmoves) && !unsupported) {
        command->kind = ZUG_UCI_COMMAND_GO_INFINITE;
    } else if (command->time_control.has_wtime &&
               command->time_control.has_btime && !unsupported) {
        command->kind = ZUG_UCI_COMMAND_GO_TIME;
    } else {
        command->kind = ZUG_UCI_COMMAND_GO_UNSUPPORTED;
    }
}

static void parse_setoption(char **tokens, size_t count, ZugUciCommand *command)
{
    size_t value_index = count;

    if (count < 3 || !token_equal(tokens[1], "name")) {
        set_command_error(command, "setoption requires name");
        return;
    }
    for (size_t i = 2; i < count; ++i) {
        if (token_equal(tokens[i], "value")) {
            value_index = i;
            break;
        }
    }
    command->option_name[0] = '\0';
    for (size_t i = 2; i < value_index; ++i) {
        if (command->option_name[0] != '\0' &&
            strlen(command->option_name) + 1 >= sizeof(command->option_name)) {
            set_command_error(command, "option name is too long");
            return;
        }
        if (command->option_name[0] != '\0') {
            (void)strncat(command->option_name, " ",
                          sizeof(command->option_name) -
                              strlen(command->option_name) - 1);
        }
        if (strlen(command->option_name) + strlen(tokens[i]) + 1 >=
            sizeof(command->option_name)) {
            set_command_error(command, "option name is too long");
            return;
        }
        (void)strncat(command->option_name, tokens[i],
                      sizeof(command->option_name) -
                          strlen(command->option_name) - 1);
    }
    if (command->option_name[0] == '\0') {
        set_command_error(command, "option name is empty");
        return;
    }
    if (value_index < count) {
        ++value_index;
        for (size_t i = value_index; i < count; ++i) {
            if (command->option_value[0] != '\0' &&
                strlen(command->option_value) + 1 >=
                    sizeof(command->option_value)) {
                set_command_error(command, "option value is too long");
                return;
            }
            if (command->option_value[0] != '\0') {
                (void)strncat(command->option_value, " ",
                              sizeof(command->option_value) -
                                  strlen(command->option_value) - 1);
            }
            if (strlen(command->option_value) + strlen(tokens[i]) + 1 >=
                sizeof(command->option_value)) {
                set_command_error(command, "option value is too long");
                return;
            }
            (void)strncat(command->option_value, tokens[i],
                          sizeof(command->option_value) -
                              strlen(command->option_value) - 1);
        }
    }
}

ZugUciParseResult zug_uci_parse(const char *line, ZugUciCommand *command)
{
    char buffer[ZUG_UCI_LINE_SIZE];
    char *tokens[ZUG_UCI_MAX_TOKENS];
    size_t count;

    assert(command != NULL);
    memset(command, 0, sizeof(*command));
    command->kind = ZUG_UCI_COMMAND_EMPTY;
    if (line == NULL || strlen(line) >= sizeof(buffer)) {
        set_command_error(command, "input line is too long");
        return ZUG_UCI_PARSE_ERROR;
    }
    (void)memcpy(buffer, line, strlen(line) + 1);
    if (strlen(buffer) > 0 && buffer[strlen(buffer) - 1] == '\r') {
        buffer[strlen(buffer) - 1] = '\0';
    }
    count = split_tokens(buffer, tokens, ZUG_UCI_MAX_TOKENS);
    if (count == 0) {
        return ZUG_UCI_PARSE_EMPTY;
    }
    if (count > ZUG_UCI_MAX_TOKENS) {
        set_command_error(command, "too many command tokens");
        return ZUG_UCI_PARSE_ERROR;
    }
    if (token_equal(tokens[0], "uci")) {
        command->kind = ZUG_UCI_COMMAND_UCI;
    } else if (token_equal(tokens[0], "isready")) {
        command->kind = ZUG_UCI_COMMAND_ISREADY;
    } else if (token_equal(tokens[0], "ucinewgame")) {
        command->kind = ZUG_UCI_COMMAND_NEWGAME;
    } else if (token_equal(tokens[0], "quit")) {
        command->kind = ZUG_UCI_COMMAND_QUIT;
    } else if (token_equal(tokens[0], "position")) {
        command->kind = ZUG_UCI_COMMAND_POSITION;
        parse_position(tokens, count, command);
    } else if (token_equal(tokens[0], "go")) {
        parse_go(tokens, count, command);
    } else if (token_equal(tokens[0], "stop")) {
        command->kind = ZUG_UCI_COMMAND_STOP;
    } else if (token_equal(tokens[0], "ponderhit")) {
        command->kind = ZUG_UCI_COMMAND_PONDERHIT;
    } else if (token_equal(tokens[0], "setoption")) {
        command->kind = ZUG_UCI_COMMAND_SETOPTION;
        parse_setoption(tokens, count, command);
    } else {
        command->kind = ZUG_UCI_COMMAND_UNKNOWN;
        return ZUG_UCI_PARSE_UNKNOWN;
    }

    return command->error[0] != '\0' ? ZUG_UCI_PARSE_ERROR : ZUG_UCI_PARSE_OK;
}

static bool entry_count_for_mb(size_t hash_mb, size_t *entry_count)
{
    size_t bytes;
    size_t count = 1;

    if (hash_mb < ZUG_UCI_MIN_HASH_MB || hash_mb > ZUG_UCI_MAX_HASH_MB ||
        hash_mb > SIZE_MAX / (size_t)1024 / (size_t)1024) {
        return false;
    }
    bytes = hash_mb * (size_t)1024 * (size_t)1024;
    while (count <= bytes / zug_tt_entry_storage_size() / 2) {
        count *= 2;
    }
    if (count < 1024) {
        count = 1024;
    }
    if (count > bytes / zug_tt_entry_storage_size()) {
        return false;
    }
    *entry_count = count;
    return true;
}

bool zug_uci_session_init(ZugUciSession *session, size_t hash_mb, char *error,
                          size_t error_size)
{
    size_t entry_count;
    ZugTTPackedEntry *entries;

    assert(session != NULL);
    memset(session, 0, sizeof(*session));
    if (!entry_count_for_mb(hash_mb, &entry_count)) {
        set_error(error, error_size, "invalid Hash size");
        return false;
    }
    entries = malloc(entry_count * sizeof(*entries));
    if (entries == NULL) {
        set_error(error, error_size, "unable to allocate Hash table");
        return false;
    }
    zug_position_startpos(&session->position);
    zug_tt_init(&session->table, entries, entry_count);
    session->entries = entries;
    session->entry_count = entry_count;
    session->position_set = false;
    if (!zug_uci_controller_create_for_session(session)) {
        free(session->entries);
        memset(session, 0, sizeof(*session));
        set_error(error, error_size, "unable to create protocol controller");
        return false;
    }
    return true;
}

void zug_uci_session_free(ZugUciSession *session)
{
    assert(session != NULL);
    zug_uci_controller_destroy_for_session(session);
    free(session->entries);
    memset(session, 0, sizeof(*session));
}

bool zug_uci_session_apply_position(ZugUciSession *session,
                                    const ZugUciCommand *command, char *error,
                                    size_t error_size)
{
    ZugPosition working;

    assert(session != NULL);
    assert(command != NULL);
    if (zug_uci_session_busy(session)) {
        set_error(error, error_size, "search already running");
        return false;
    }
    if (command->kind != ZUG_UCI_COMMAND_POSITION) {
        set_error(error, error_size, "not a position command");
        return false;
    }
    if (command->position_source == ZUG_UCI_POSITION_STARTPOS) {
        zug_position_startpos(&working);
    } else if (!zug_fen_parse_legal(command->fen, &working, NULL)) {
        set_error(error, error_size, "invalid FEN");
        return false;
    }
    for (size_t i = 0; i < command->move_count; ++i) {
        ZugMove move;
        ZugMoveParseError move_error;
        ZugUndo undo;
        if (!zug_move_parse(command->moves[i], &working, &move, &move_error) ||
            !zug_move_is_legal(&working, move)) {
            (void)snprintf(error, error_size, "illegal move %s",
                           command->moves[i]);
            return false;
        }
        zug_position_make(&working, move, &undo);
        if (working.hash != zug_position_hash(&working)) {
            set_error(error, error_size, "position hash mismatch");
            return false;
        }
    }
    session->position = working;
    session->position_set = true;
    return true;
}

bool zug_uci_session_resize_hash(ZugUciSession *session, size_t hash_mb,
                                 char *error, size_t error_size)
{
    size_t entry_count;
    ZugTTPackedEntry *entries;

    assert(session != NULL);
    if (zug_uci_session_busy(session)) {
        set_error(error, error_size, "search already running");
        return false;
    }
    if (!entry_count_for_mb(hash_mb, &entry_count)) {
        set_error(error, error_size, "invalid Hash size");
        return false;
    }
    entries = malloc(entry_count * sizeof(*entries));
    if (entries == NULL) {
        set_error(error, error_size, "unable to allocate Hash table");
        return false;
    }
    zug_tt_init(&session->table, entries, entry_count);
    free(session->entries);
    session->entries = entries;
    session->entry_count = entry_count;
    return true;
}

void zug_uci_session_new_game(ZugUciSession *session)
{
    assert(session != NULL);
    if (!zug_uci_session_busy(session)) {
        zug_tt_new_generation(&session->table);
    }
}
