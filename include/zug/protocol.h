#ifndef ZUG_PROTOCOL_H
#define ZUG_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>

#include "zug/position.h"
#include "zug/search.h"
#include "zug/transposition.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    ZUG_UCI_FEN_SIZE = 128,
    ZUG_UCI_MOVE_SIZE = 6,
    ZUG_UCI_MAX_MOVES = 512,
    ZUG_UCI_OPTION_SIZE = 128,
    ZUG_UCI_ERROR_SIZE = 160,
};

typedef enum {
    ZUG_UCI_COMMAND_EMPTY = 0,
    ZUG_UCI_COMMAND_UNKNOWN,
    ZUG_UCI_COMMAND_UCI,
    ZUG_UCI_COMMAND_ISREADY,
    ZUG_UCI_COMMAND_NEWGAME,
    ZUG_UCI_COMMAND_QUIT,
    ZUG_UCI_COMMAND_POSITION,
    ZUG_UCI_COMMAND_GO_DEPTH,
    ZUG_UCI_COMMAND_GO_MOVETIME,
    ZUG_UCI_COMMAND_GO_TIME,
    ZUG_UCI_COMMAND_GO_NODES,
    ZUG_UCI_COMMAND_GO_MATE,
    ZUG_UCI_COMMAND_GO_INFINITE,
    ZUG_UCI_COMMAND_GO_PONDER,
    ZUG_UCI_COMMAND_GO_UNSUPPORTED,
    ZUG_UCI_COMMAND_STOP,
    ZUG_UCI_COMMAND_PONDERHIT,
    ZUG_UCI_COMMAND_SETOPTION
} ZugUciCommandKind;

typedef enum {
    ZUG_UCI_POSITION_STARTPOS = 0,
    ZUG_UCI_POSITION_FEN
} ZugUciPositionSource;

typedef struct ZugUciTimeControl {
    bool has_wtime;
    bool has_btime;
    bool has_winc;
    bool has_binc;
    bool has_movestogo;
    int wtime_ms;
    int btime_ms;
    int winc_ms;
    int binc_ms;
    int movestogo;
} ZugUciTimeControl;

typedef struct ZugUciCommand {
    ZugUciCommandKind kind;
    ZugUciPositionSource position_source;
    int value;
    ZugUciTimeControl time_control;
    char fen[ZUG_UCI_FEN_SIZE];
    char moves[ZUG_UCI_MAX_MOVES][ZUG_UCI_MOVE_SIZE];
    size_t move_count;
    char searchmoves[ZUG_UCI_MAX_MOVES][ZUG_UCI_MOVE_SIZE];
    size_t searchmove_count;
    bool has_searchmoves;
    char option_name[ZUG_UCI_OPTION_SIZE];
    char option_value[ZUG_UCI_OPTION_SIZE];
    char error[ZUG_UCI_ERROR_SIZE];
} ZugUciCommand;

typedef enum {
    ZUG_UCI_PARSE_OK = 0,
    ZUG_UCI_PARSE_EMPTY,
    ZUG_UCI_PARSE_UNKNOWN,
    ZUG_UCI_PARSE_ERROR
} ZugUciParseResult;

/* Parse one bounded UCI line. Empty and unknown lines are successful
 * classifications; malformed supported commands return an error. */
ZugUciParseResult zug_uci_parse(const char *line, ZugUciCommand *command);

typedef struct ZugUciSession {
    ZugPosition position;
    ZugTTPackedEntry *entries;
    size_t entry_count;
    ZugTranspositionTable table;
    bool position_set;
    struct ZugUciController *controller;
} ZugUciSession;

typedef enum {
    ZUG_UCI_EVENT_NONE = 0,
    ZUG_UCI_EVENT_INFO,
    ZUG_UCI_EVENT_BESTMOVE,
    ZUG_UCI_EVENT_ERROR,
    ZUG_UCI_EVENT_DONE
} ZugUciEventKind;

typedef struct ZugUciEvent {
    ZugUciEventKind kind;
    int depth;
    int32_t score;
    uint64_t nodes;
    ZugMove best_move;
    bool mate_score;
    int mate_moves;
    ZugMove pv[ZUG_SEARCH_PV_MAX_LENGTH];
    size_t pv_count;
    char error[ZUG_UCI_ERROR_SIZE];
} ZugUciEvent;

bool zug_uci_session_busy(const ZugUciSession *session);
bool zug_uci_session_start_search(ZugUciSession *session,
                                  const ZugUciCommand *command, char *error,
                                  size_t error_size);
bool zug_uci_session_stop_search(ZugUciSession *session, char *error,
                                 size_t error_size);
bool zug_uci_session_ponderhit(ZugUciSession *session, char *error,
                               size_t error_size);
bool zug_uci_session_search_is_unbounded(const ZugUciSession *session);
bool zug_uci_session_poll_event(ZugUciSession *session, ZugUciEvent *event);
int zug_uci_session_event_fd(const ZugUciSession *session);
void zug_uci_session_finish_search(ZugUciSession *session);

/* Initialize the session and allocate a caller-owned table for hash_mb.
 * hash_mb must be in 1..1024. */
bool zug_uci_session_init(ZugUciSession *session, size_t hash_mb, char *error,
                          size_t error_size);
void zug_uci_session_free(ZugUciSession *session);

/* Apply a complete position command transactionally. */
bool zug_uci_session_apply_position(ZugUciSession *session,
                                    const ZugUciCommand *command, char *error,
                                    size_t error_size);

/* Resize the table transactionally. */
bool zug_uci_session_resize_hash(ZugUciSession *session, size_t hash_mb,
                                 char *error, size_t error_size);
void zug_uci_session_new_game(ZugUciSession *session);

#ifdef __cplusplus
}
#endif

#endif
