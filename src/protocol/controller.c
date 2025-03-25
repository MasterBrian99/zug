#include "zug/protocol.h"

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "protocol_internal.h"
#include "zug/fen.h"
#include "zug/legal.h"
#include "zug/move.h"
#include "zug/time_control.h"

#define ZUG_UCI_EVENT_CAPACITY 130U

typedef struct ZugUciController {
    pthread_t worker;
    pthread_mutex_t mutex;
    int notify_read;
    int notify_write;
    bool worker_started;
    bool busy;
    bool quit_requested;
    ZugPosition position;
    ZugMove searchmoves[ZUG_UCI_MAX_MOVES];
    size_t searchmove_count;
    ZugControlledOptions options;
    ZugSearchControl control;
    ZugUciEvent events[ZUG_UCI_EVENT_CAPACITY];
    size_t event_head;
    size_t event_count;
    ZugUciSession *session;
} ZugUciController;

static void set_error(char *error, size_t error_size, const char *message)
{
    if (error != NULL && error_size > 0) {
        (void)snprintf(error, error_size, "%s", message);
    }
}

static void notify(ZugUciController *controller)
{
    const uint8_t byte = 1;
    ssize_t written;

    do {
        written = write(controller->notify_write, &byte, sizeof(byte));
    } while (written < 0 && errno == EINTR);
}

static void push_event(ZugUciController *controller, const ZugUciEvent *event)
{
    pthread_mutex_lock(&controller->mutex);
    if (controller->event_count < ZUG_UCI_EVENT_CAPACITY) {
        size_t index = (controller->event_head + controller->event_count) %
                       ZUG_UCI_EVENT_CAPACITY;
        controller->events[index] = *event;
        ++controller->event_count;
    }
    pthread_mutex_unlock(&controller->mutex);
    notify(controller);
}

static void event_info(ZugUciController *controller, int depth, int32_t score,
                       uint64_t nodes)
{
    ZugUciEvent event = {
        .kind = ZUG_UCI_EVENT_INFO,
        .depth = depth,
        .score = score,
        .nodes = nodes,
    };

    zug_search_extract_pv(&controller->position, &controller->session->table,
                          (size_t)depth, event.pv, &event.pv_count);
    event.mate_score =
        score >= ZUG_SEARCH_MATE_BOUND || score <= -ZUG_SEARCH_MATE_BOUND;
    if (event.mate_score) {
        int32_t magnitude = score >= 0 ? score : -score;

        event.mate_moves = (ZUG_SEARCH_MATE - magnitude + 1) / 2;
        if (score < 0) {
            event.mate_moves = -event.mate_moves;
        }
    }
    push_event(controller, &event);
}

static void on_iteration(int depth, int32_t score, uint64_t nodes,
                         void *context)
{
    event_info(context, depth, score, nodes);
}

static void *worker_main(void *argument)
{
    ZugUciController *controller = argument;
    ZugControlledResult result;
    ZugUciEvent event;

    zug_search_controlled(&controller->position, &controller->options, &result);
    event = (ZugUciEvent){
        .kind = ZUG_UCI_EVENT_BESTMOVE,
        .best_move = result.best_move,
        .score = result.score,
        .nodes = result.nodes,
        .depth = result.depth_completed,
    };
    push_event(controller, &event);
    event = (ZugUciEvent){.kind = ZUG_UCI_EVENT_DONE};
    push_event(controller, &event);
    notify(controller);
    return NULL;
}

static bool create_controller(ZugUciSession *session)
{
    ZugUciController *controller = calloc(1, sizeof(*controller));
    int pipe_fds[2] = {-1, -1};

    if (controller == NULL) {
        return false;
    }
    if (pipe(pipe_fds) != 0 ||
        pthread_mutex_init(&controller->mutex, NULL) != 0) {
        if (pipe_fds[0] >= 0) {
            (void)close(pipe_fds[0]);
        }
        if (pipe_fds[1] >= 0) {
            (void)close(pipe_fds[1]);
        }
        free(controller);
        return false;
    }
    zug_search_control_init(&controller->control);
    controller->notify_read = pipe_fds[0];
    controller->notify_write = pipe_fds[1];
    (void)fcntl(controller->notify_read, F_SETFL, O_NONBLOCK);
    controller->session = session;
    session->controller = (struct ZugUciController *)controller;
    return true;
}

static ZugUciController *controller_of(ZugUciSession *session)
{
    return (ZugUciController *)session->controller;
}

static void join_worker(ZugUciController *controller)
{
    if (controller->worker_started) {
        (void)pthread_join(controller->worker, NULL);
        controller->worker_started = false;
    }
}

static void destroy_controller(ZugUciController *controller)
{
    if (controller == NULL) {
        return;
    }
    zug_search_control_stop(&controller->control);
    join_worker(controller);
    (void)close(controller->notify_read);
    (void)close(controller->notify_write);
    (void)pthread_mutex_destroy(&controller->mutex);
    free(controller);
}

static bool command_to_options(ZugUciController *controller,
                               const ZugUciCommand *command, char *error,
                               size_t error_size)
{
    int64_t budget = 0;

    controller->options = (ZugControlledOptions){
        .max_depth = ZUG_SEARCH_MAX_DEPTH,
        .table = &controller->session->table,
        .control = &controller->control,
        .on_iteration = on_iteration,
        .callback_context = controller,
    };
    switch (command->kind) {
    case ZUG_UCI_COMMAND_GO_DEPTH:
        if (command->value < 1 || command->value > ZUG_SEARCH_MAX_DEPTH) {
            set_error(error, error_size, "invalid depth");
            return false;
        }
        controller->options.max_depth = command->value;
        break;
    case ZUG_UCI_COMMAND_GO_MOVETIME:
        if (command->value < 1) {
            set_error(error, error_size, "invalid movetime");
            return false;
        }
        controller->options.time_budget_ms = command->value;
        break;
    case ZUG_UCI_COMMAND_GO_TIME: {
        const ZugUciTimeControl *parsed = &command->time_control;
        ZugTimeControl time_control = {
            .white_time_ms = parsed->wtime_ms,
            .black_time_ms = parsed->btime_ms,
            .white_increment_ms = parsed->has_winc ? parsed->winc_ms : 0,
            .black_increment_ms = parsed->has_binc ? parsed->binc_ms : 0,
            .moves_to_go = parsed->has_movestogo ? parsed->movestogo : 0,
            .side_to_move = controller->position.side_to_move,
        };
        budget = zug_time_control_budget_ms(&time_control);
        controller->options.time_budget_ms = budget > 0 ? budget : 1;
        break;
    }
    case ZUG_UCI_COMMAND_GO_NODES:
        if (command->value < 1) {
            set_error(error, error_size, "invalid node limit");
            return false;
        }
        controller->options.node_limit = (uint64_t)command->value;
        break;
    case ZUG_UCI_COMMAND_GO_MATE:
        if (command->value < 1 || command->value > ZUG_SEARCH_MAX_DEPTH / 2) {
            set_error(error, error_size, "invalid mate limit");
            return false;
        }
        controller->options.mate_limit = command->value;
        break;
    case ZUG_UCI_COMMAND_GO_INFINITE:
        controller->control.infinite = true;
        break;
    case ZUG_UCI_COMMAND_GO_PONDER:
        controller->control.infinite = true;
        controller->control.ponder = true;
        break;
    case ZUG_UCI_COMMAND_GO_UNSUPPORTED:
    case ZUG_UCI_COMMAND_EMPTY:
    case ZUG_UCI_COMMAND_UNKNOWN:
    case ZUG_UCI_COMMAND_UCI:
    case ZUG_UCI_COMMAND_ISREADY:
    case ZUG_UCI_COMMAND_NEWGAME:
    case ZUG_UCI_COMMAND_QUIT:
    case ZUG_UCI_COMMAND_POSITION:
    case ZUG_UCI_COMMAND_STOP:
    case ZUG_UCI_COMMAND_PONDERHIT:
    case ZUG_UCI_COMMAND_SETOPTION:
        set_error(error, error_size, "unsupported go mode");
        return false;
    }
    for (size_t i = 0; i < command->searchmove_count; ++i) {
        ZugMove move;
        ZugMoveParseError parse_error;

        if (!zug_move_parse(command->searchmoves[i], &controller->position,
                            &move, &parse_error) ||
            !zug_move_is_legal(&controller->position, move)) {
            set_error(error, error_size, "illegal search move");
            return false;
        }
        for (size_t j = 0; j < i; ++j) {
            if (controller->searchmoves[j] == move) {
                set_error(error, error_size, "duplicate search move");
                return false;
            }
        }
        controller->searchmoves[i] = move;
    }
    controller->searchmove_count = command->searchmove_count;
    controller->options.searchmoves = controller->searchmoves;
    controller->options.searchmove_count = controller->searchmove_count;
    return true;
}

bool zug_uci_session_busy(const ZugUciSession *session)
{
    ZugUciController *controller;
    bool busy;

    assert(session != NULL);
    controller = (ZugUciController *)session->controller;
    if (controller == NULL) {
        return false;
    }
    pthread_mutex_lock(&controller->mutex);
    busy = controller->busy;
    pthread_mutex_unlock(&controller->mutex);
    return busy;
}

bool zug_uci_session_start_search(ZugUciSession *session,
                                  const ZugUciCommand *command, char *error,
                                  size_t error_size)
{
    ZugUciController *controller;

    assert(session != NULL);
    assert(command != NULL);
    controller = controller_of(session);
    if (controller == NULL || zug_uci_session_busy(session)) {
        set_error(error, error_size, "search already running");
        return false;
    }
    join_worker(controller);
    controller->position = session->position;
    controller->searchmove_count = 0;
    zug_search_control_init(&controller->control);
    if (!command_to_options(controller, command, error, error_size)) {
        return false;
    }
    controller->busy = true;
    controller->worker_started =
        pthread_create(&controller->worker, NULL, worker_main, controller) == 0;
    if (!controller->worker_started) {
        controller->busy = false;
        set_error(error, error_size, "unable to create search worker");
        return false;
    }
    return true;
}

bool zug_uci_session_stop_search(ZugUciSession *session, char *error,
                                 size_t error_size)
{
    ZugUciController *controller;

    assert(session != NULL);
    controller = controller_of(session);
    if (controller == NULL || !controller->busy) {
        set_error(error, error_size, "no search running");
        return false;
    }
    zug_search_control_stop(&controller->control);
    join_worker(controller);
    return true;
}

bool zug_uci_session_ponderhit(ZugUciSession *session, char *error,
                               size_t error_size)
{
    ZugUciController *controller;

    assert(session != NULL);
    controller = controller_of(session);
    if (controller == NULL || !controller->busy) {
        set_error(error, error_size, "no ponder search running");
        return false;
    }
    zug_search_control_ponderhit(&controller->control);
    return true;
}

bool zug_uci_session_search_is_unbounded(const ZugUciSession *session)
{
    const ZugUciController *controller;
    bool unbounded;

    assert(session != NULL);
    controller = (const ZugUciController *)session->controller;
    if (controller == NULL) {
        return false;
    }
    unbounded = controller->control.infinite;
    return unbounded;
}

bool zug_uci_session_poll_event(ZugUciSession *session, ZugUciEvent *event)
{
    ZugUciController *controller;
    uint8_t byte;

    assert(session != NULL);
    assert(event != NULL);
    controller = controller_of(session);
    if (controller == NULL) {
        return false;
    }
    (void)read(controller->notify_read, &byte, sizeof(byte));
    pthread_mutex_lock(&controller->mutex);
    if (controller->event_count == 0) {
        pthread_mutex_unlock(&controller->mutex);
        return false;
    }
    *event = controller->events[controller->event_head];
    controller->event_head =
        (controller->event_head + 1) % ZUG_UCI_EVENT_CAPACITY;
    --controller->event_count;
    if (event->kind == ZUG_UCI_EVENT_DONE) {
        controller->busy = false;
    }
    pthread_mutex_unlock(&controller->mutex);
    return true;
}

int zug_uci_session_event_fd(const ZugUciSession *session)
{
    const ZugUciController *controller;

    assert(session != NULL);
    controller = (const ZugUciController *)session->controller;
    return controller == NULL ? -1 : controller->notify_read;
}

void zug_uci_session_finish_search(ZugUciSession *session)
{
    ZugUciController *controller;

    assert(session != NULL);
    controller = controller_of(session);
    if (controller != NULL && !controller->busy) {
        controller->worker_started = false;
    }
}

void zug_uci_controller_destroy_for_session(ZugUciSession *session)
{
    ZugUciController *controller;

    assert(session != NULL);
    controller = controller_of(session);
    destroy_controller(controller);
    session->controller = NULL;
}

bool zug_uci_controller_create_for_session(ZugUciSession *session)
{
    assert(session != NULL);
    return create_controller(session);
}
