#include <errno.h>
#include <inttypes.h>
#include <poll.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "zug/protocol.h"
#include "zug/version.h"

enum {
    ZUG_EXIT_OK = 0,
    ZUG_EXIT_RUNTIME = 1,
    ZUG_EXIT_USAGE = 2,
};

static void print_usage(FILE *stream)
{
    fputs("Usage: zug [OPTION]\n"
          "\n"
          "Classical chess engine (UCI).\n"
          "\n"
          "Options:\n"
          "  -h, --help     Show this help and exit\n"
          "      --version  Show version and exit\n"
          "\n"
          "Exit codes:\n"
          "  0  success\n"
          "  1  runtime failure\n"
          "  2  invalid command-line arguments\n",
          stream);
}

static void print_error(const char *message)
{
    printf("info string error: %s\n", message);
    (void)fflush(stdout);
}

static void print_score(int32_t score)
{
    if (score >= ZUG_SEARCH_MATE_BOUND || score <= -ZUG_SEARCH_MATE_BOUND) {
        int32_t magnitude = score >= 0 ? score : -score;
        int32_t moves = (ZUG_SEARCH_MATE - magnitude + 1) / 2;

        if (score < 0) {
            moves = -moves;
        }
        printf("mate %" PRId32, moves);
    } else {
        printf("cp %" PRId32, score);
    }
}

static void print_pv(const ZugUciEvent *event)
{
    printf(" pv");
    for (size_t i = 0; i < event->pv_count; ++i) {
        char name[ZUG_MOVE_NAME_SIZE];

        if (zug_move_name(event->pv[i], name, sizeof(name)) >= 0) {
            printf(" %s", name);
        }
    }
}

static void print_event(const ZugUciEvent *event)
{
    if (event->kind == ZUG_UCI_EVENT_INFO) {
        printf("info depth %d score ", event->depth);
        print_score(event->score);
        printf(" nodes %" PRIu64, event->nodes);
        print_pv(event);
        putchar('\n');
        (void)fflush(stdout);
    } else if (event->kind == ZUG_UCI_EVENT_BESTMOVE) {
        char name[ZUG_MOVE_NAME_SIZE];
        const char *output = "0000";

        if (!zug_move_is_none(event->best_move) &&
            zug_move_name(event->best_move, name, sizeof(name)) >= 0) {
            output = name;
        }
        printf("bestmove %s\n", output);
        (void)fflush(stdout);
    }
}

static void drain_events(ZugUciSession *session)
{
    ZugUciEvent event;

    while (zug_uci_session_poll_event(session, &event)) {
        print_event(&event);
    }
}

static bool parse_hash_value(const char *text, size_t *value)
{
    char *end;
    unsigned long parsed;

    if (text == NULL || *text == '\0' || *text == '-') {
        return false;
    }
    parsed = strtoul(text, &end, 10);
    if (*end != '\0' || parsed < 1UL || parsed > 1024UL) {
        return false;
    }
    *value = (size_t)parsed;
    return true;
}

static bool handle_command(ZugUciSession *session, const ZugUciCommand *command,
                           bool *quit)
{
    char error[ZUG_UCI_ERROR_SIZE] = {0};

    switch (command->kind) {
    case ZUG_UCI_COMMAND_UCI:
        printf("id name zug %s\n", zug_version_string());
        puts("id author Zug");
        puts("uciok");
        (void)fflush(stdout);
        break;
    case ZUG_UCI_COMMAND_ISREADY:
        puts("readyok");
        (void)fflush(stdout);
        break;
    case ZUG_UCI_COMMAND_NEWGAME:
        if (zug_uci_session_busy(session)) {
            print_error("search already running");
        } else {
            zug_uci_session_new_game(session);
        }
        break;
    case ZUG_UCI_COMMAND_QUIT:
        if (zug_uci_session_busy(session)) {
            (void)zug_uci_session_stop_search(session, error, sizeof(error));
            drain_events(session);
        }
        *quit = true;
        break;
    case ZUG_UCI_COMMAND_POSITION:
        if (!zug_uci_session_apply_position(session, command, error,
                                            sizeof(error))) {
            print_error(error);
        }
        break;
    case ZUG_UCI_COMMAND_GO_DEPTH:
    case ZUG_UCI_COMMAND_GO_MOVETIME:
    case ZUG_UCI_COMMAND_GO_TIME:
    case ZUG_UCI_COMMAND_GO_NODES:
    case ZUG_UCI_COMMAND_GO_MATE:
    case ZUG_UCI_COMMAND_GO_INFINITE:
    case ZUG_UCI_COMMAND_GO_PONDER:
        if (!zug_uci_session_start_search(session, command, error,
                                          sizeof(error))) {
            print_error(error);
        }
        break;
    case ZUG_UCI_COMMAND_GO_UNSUPPORTED:
        print_error("unsupported go mode");
        break;
    case ZUG_UCI_COMMAND_STOP:
        if (zug_uci_session_busy(session) &&
            !zug_uci_session_stop_search(session, error, sizeof(error))) {
            print_error(error);
        }
        break;
    case ZUG_UCI_COMMAND_PONDERHIT:
        if (!zug_uci_session_ponderhit(session, error, sizeof(error))) {
            print_error(error);
        }
        break;
    case ZUG_UCI_COMMAND_SETOPTION:
        if (strcasecmp(command->option_name, "Hash") == 0) {
            size_t hash_mb;

            if (!parse_hash_value(command->option_value, &hash_mb) ||
                !zug_uci_session_resize_hash(session, hash_mb, error,
                                             sizeof(error))) {
                if (error[0] == '\0') {
                    (void)snprintf(error, sizeof(error), "%s",
                                   "invalid Hash size");
                }
                print_error(error);
            }
        }
        break;
    case ZUG_UCI_COMMAND_EMPTY:
    case ZUG_UCI_COMMAND_UNKNOWN:
        break;
    }
    return true;
}

static int run_uci(void)
{
    ZugUciSession session;
    char init_error[ZUG_UCI_ERROR_SIZE];
    char *line = NULL;
    size_t line_capacity = 0;
    bool quit = false;

    if (!zug_uci_session_init(&session, 16, init_error, sizeof(init_error))) {
        fprintf(stderr, "zug: %s\n", init_error);
        return ZUG_EXIT_RUNTIME;
    }
    (void)setvbuf(stdin, NULL, _IONBF, 0);

    while (!quit) {
        struct pollfd fds[2];
        nfds_t nfds = 1;
        int event_index = -1;
        int poll_result;

        drain_events(&session);
        fds[0].fd = fileno(stdin);
        fds[0].events = POLLIN;
        fds[0].revents = 0;
        if (zug_uci_session_busy(&session)) {
            event_index = (int)nfds;
            fds[nfds].fd = zug_uci_session_event_fd(&session);
            fds[nfds].events = POLLIN;
            fds[nfds].revents = 0;
            ++nfds;
        }
        poll_result = poll(fds, nfds, -1);
        if (poll_result < 0) {
            if (errno == EINTR) {
                continue;
            }
            fprintf(stderr, "zug: poll failed\n");
            break;
        }
        if (event_index >= 0 && fds[event_index].revents != 0) {
            drain_events(&session);
        }
        if ((fds[0].revents & (POLLIN | POLLHUP)) != 0) {
            ZugUciCommand command;
            ZugUciParseResult parse_result;

            if (getline(&line, &line_capacity, stdin) < 0) {
                if (zug_uci_session_busy(&session) &&
                    zug_uci_session_search_is_unbounded(&session)) {
                    char error[ZUG_UCI_ERROR_SIZE];
                    (void)zug_uci_session_stop_search(&session, error,
                                                      sizeof(error));
                    drain_events(&session);
                }
                while (zug_uci_session_busy(&session)) {
                    struct pollfd event_fd = {
                        .fd = zug_uci_session_event_fd(&session),
                        .events = POLLIN,
                    };
                    (void)poll(&event_fd, 1, -1);
                    drain_events(&session);
                }
                quit = true;
                continue;
            }
            parse_result = zug_uci_parse(line, &command);
            if (parse_result == ZUG_UCI_PARSE_ERROR) {
                print_error(command.error);
                continue;
            }
            (void)handle_command(&session, &command, &quit);
        }
    }

    free(line);
    zug_uci_session_free(&session);
    return ZUG_EXIT_OK;
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage(stdout);
            return ZUG_EXIT_OK;
        }
        if (strcmp(argv[i], "--version") == 0) {
            printf("zug %s\n", zug_version_string());
            return ZUG_EXIT_OK;
        }
        fprintf(stderr, "zug: unknown option '%s'\n", argv[i]);
        fputs("zug: try 'zug --help'\n", stderr);
        return ZUG_EXIT_USAGE;
    }
    return run_uci();
}
