#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "zug/protocol.h"
#include "zug/version.h"

enum {
    EXIT_OK = 0,
    EXIT_RUNTIME = 1,
    EXIT_USAGE = 2,
    DEFAULT_MAX_CLIENTS = 8,
    MAX_CLIENTS = 64,
    LINE_SIZE = 4096
};

typedef struct DaemonState DaemonState;

typedef struct Client {
    DaemonState *daemon;
    int fd;
    pthread_t thread;
    bool active;
    bool started;
} Client;

struct DaemonState {
    int listener;
    int signal_read;
    int signal_write;
    const char *socket_path;
    int max_clients;
    Client clients[MAX_CLIENTS];
    pthread_mutex_t mutex;
    volatile sig_atomic_t shutting_down;
};

static DaemonState *g_daemon;

static void usage(FILE *stream)
{
    fputs("Usage: zugd --socket <PATH> [--max-clients <N>]\n\n"
          "Run newline-delimited UCI sessions over a local Unix socket.\n\n"
          "Options:\n"
          "      --socket <PATH>       Socket path (required)\n"
          "      --max-clients <N>     Concurrent client limit (default 8)\n"
          "  -h, --help                Show this help and exit\n"
          "      --version             Show version and exit\n\n"
          "The daemon exposes no TCP socket and provides no authentication.\n",
          stream);
}

static void on_signal(int signal_number)
{
    const uint8_t byte = (uint8_t)signal_number;

    if (g_daemon != NULL) {
        (void)write(g_daemon->signal_write, &byte, sizeof(byte));
    }
}

static void send_line(int fd, const char *line)
{
    size_t length = strlen(line);
    size_t offset = 0;

    while (offset < length) {
        ssize_t written =
            send(fd, line + offset, length - offset, MSG_NOSIGNAL);
        if (written <= 0) {
            return;
        }
        offset += (size_t)written;
    }
}

static void send_event(int fd, const ZugUciEvent *event)
{
    char line[8192];
    size_t offset = 0;

    if (event->kind == ZUG_UCI_EVENT_INFO) {
        int written = snprintf(
            line, sizeof(line), "info depth %d score cp %d nodes %llu pv",
            event->depth, event->score, (unsigned long long)event->nodes);
        if (written < 0 || (size_t)written >= sizeof(line)) {
            return;
        }
        offset = (size_t)written;
        for (size_t i = 0; i < event->pv_count; ++i) {
            char move[ZUG_MOVE_NAME_SIZE];
            int move_length = zug_move_name(event->pv[i], move, sizeof(move));
            if (move_length < 0 ||
                offset + (size_t)move_length + 2 >= sizeof(line)) {
                break;
            }
            line[offset++] = ' ';
            (void)memcpy(line + offset, move, (size_t)move_length);
            offset += (size_t)move_length;
        }
        line[offset++] = '\n';
        line[offset] = '\0';
        send_line(fd, line);
    } else if (event->kind == ZUG_UCI_EVENT_BESTMOVE) {
        char move[ZUG_MOVE_NAME_SIZE];
        const char *name = "0000";
        if (!zug_move_is_none(event->best_move) &&
            zug_move_name(event->best_move, move, sizeof(move)) >= 0) {
            name = move;
        }
        (void)snprintf(line, sizeof(line), "bestmove %s\n", name);
        send_line(fd, line);
    }
}

static void *client_main(void *argument)
{
    Client *client = argument;
    ZugUciSession session;
    char error[ZUG_UCI_ERROR_SIZE];
    char line[LINE_SIZE];
    size_t used = 0;

    if (!zug_uci_session_init(&session, 16, error, sizeof(error))) {
        close(client->fd);
        return NULL;
    }
    while (!client->daemon->shutting_down) {
        struct pollfd fds[2] = {
            {.fd = client->fd, .events = POLLIN},
            {.fd = zug_uci_session_event_fd(&session), .events = POLLIN},
        };
        int result = poll(fds, 2, -1);

        if (result < 0 && errno == EINTR) {
            continue;
        }
        if (result < 0 || (fds[0].revents & (POLLIN | POLLHUP)) != 0) {
            ssize_t received =
                recv(client->fd, line + used, sizeof(line) - used - 1, 0);
            if (received <= 0) {
                break;
            }
            used += (size_t)received;
            line[used] = '\0';
            char *start = line;
            char *newline;
            while ((newline = strchr(start, '\n')) != NULL) {
                ZugUciCommand command;
                char saved = *newline;
                *newline = '\0';
                if (zug_uci_parse(start, &command) == ZUG_UCI_PARSE_ERROR) {
                    char response[ZUG_UCI_ERROR_SIZE + 20];
                    (void)snprintf(response, sizeof(response),
                                   "info string error: %s\n", command.error);
                    send_line(client->fd, response);
                } else if (command.kind == ZUG_UCI_COMMAND_UCI) {
                    char response[128];
                    (void)snprintf(response, sizeof(response),
                                   "id name zugd %s\nid author Zug\nuciok\n",
                                   zug_version_string());
                    send_line(client->fd, response);
                } else if (command.kind == ZUG_UCI_COMMAND_ISREADY) {
                    send_line(client->fd, "readyok\n");
                } else if (command.kind == ZUG_UCI_COMMAND_POSITION) {
                    if (!zug_uci_session_apply_position(&session, &command,
                                                        error, sizeof(error))) {
                        char response[ZUG_UCI_ERROR_SIZE + 20];
                        (void)snprintf(response, sizeof(response),
                                       "info string error: %s\n", error);
                        send_line(client->fd, response);
                    }
                } else if (command.kind >= ZUG_UCI_COMMAND_GO_DEPTH &&
                           command.kind <= ZUG_UCI_COMMAND_GO_PONDER) {
                    if (!zug_uci_session_start_search(&session, &command, error,
                                                      sizeof(error))) {
                        char response[ZUG_UCI_ERROR_SIZE + 20];
                        (void)snprintf(response, sizeof(response),
                                       "info string error: %s\n", error);
                        send_line(client->fd, response);
                    }
                } else if (command.kind == ZUG_UCI_COMMAND_STOP) {
                    (void)zug_uci_session_stop_search(&session, error,
                                                      sizeof(error));
                } else if (command.kind == ZUG_UCI_COMMAND_PONDERHIT) {
                    (void)zug_uci_session_ponderhit(&session, error,
                                                    sizeof(error));
                } else if (command.kind == ZUG_UCI_COMMAND_NEWGAME) {
                    zug_uci_session_new_game(&session);
                } else if (command.kind == ZUG_UCI_COMMAND_SETOPTION &&
                           strcasecmp(command.option_name, "Hash") == 0) {
                    char *end;
                    unsigned long hash_mb =
                        strtoul(command.option_value, &end, 10);
                    if (*end != '\0' || hash_mb < 1 || hash_mb > 1024 ||
                        !zug_uci_session_resize_hash(&session, (size_t)hash_mb,
                                                     error, sizeof(error))) {
                        char response[ZUG_UCI_ERROR_SIZE + 20];
                        (void)snprintf(response, sizeof(response),
                                       "info string error: %s\n", error);
                        send_line(client->fd, response);
                    }
                } else if (command.kind == ZUG_UCI_COMMAND_QUIT) {
                    break;
                }
                *newline = saved;
                start = newline + 1;
            }
            if (start != line) {
                size_t remaining = used - (size_t)(start - line);
                (void)memmove(line, start, remaining);
                used = remaining;
            }
        }
        if (fds[1].revents != 0) {
            ZugUciEvent event;
            while (zug_uci_session_poll_event(&session, &event)) {
                send_event(client->fd, &event);
            }
        }
    }
    if (zug_uci_session_busy(&session)) {
        (void)zug_uci_session_stop_search(&session, error, sizeof(error));
    }
    close(client->fd);
    zug_uci_session_free(&session);
    pthread_mutex_lock(&client->daemon->mutex);
    client->active = false;
    pthread_mutex_unlock(&client->daemon->mutex);
    return NULL;
}

static void reap_clients(DaemonState *daemon)
{
    for (int i = 0; i < daemon->max_clients; ++i) {
        pthread_t thread;
        bool reap = false;

        pthread_mutex_lock(&daemon->mutex);
        if (!daemon->clients[i].active && daemon->clients[i].started) {
            thread = daemon->clients[i].thread;
            daemon->clients[i].started = false;
            reap = true;
        }
        pthread_mutex_unlock(&daemon->mutex);
        if (reap) {
            (void)pthread_join(thread, NULL);
        }
    }
}

static int parse_positive(const char *text)
{
    char *end;
    long value = strtol(text, &end, 10);

    return *text != '\0' && *end == '\0' && value > 0 && value <= MAX_CLIENTS
               ? (int)value
               : -1;
}

int main(int argc, char **argv)
{
    DaemonState daemon = {
        .listener = -1,
        .signal_read = -1,
        .signal_write = -1,
        .max_clients = DEFAULT_MAX_CLIENTS,
    };
    struct sockaddr_un address;
    struct sigaction action = {.sa_handler = on_signal};
    int status = EXIT_OK;

    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(stdout);
            return EXIT_OK;
        }
        if (strcmp(argv[i], "--version") == 0) {
            printf("zugd %s\n", zug_version_string());
            return EXIT_OK;
        }
        if (strcmp(argv[i], "--socket") == 0 && i + 1 < argc) {
            daemon.socket_path = argv[++i];
        } else if (strcmp(argv[i], "--max-clients") == 0 && i + 1 < argc) {
            daemon.max_clients = parse_positive(argv[++i]);
            if (daemon.max_clients < 1) {
                fputs("zugd: invalid max-clients\n", stderr);
                return EXIT_USAGE;
            }
        } else {
            fprintf(stderr, "zugd: invalid option '%s'\n", argv[i]);
            return EXIT_USAGE;
        }
    }
    if (daemon.socket_path == NULL ||
        strlen(daemon.socket_path) >= sizeof(address.sun_path)) {
        fputs("zugd: --socket PATH is required and must fit AF_UNIX\n", stderr);
        return EXIT_USAGE;
    }
    if (pthread_mutex_init(&daemon.mutex, NULL) != 0) {
        return EXIT_RUNTIME;
    }
    {
        int signal_fds[2];
        if (pipe(signal_fds) != 0) {
            pthread_mutex_destroy(&daemon.mutex);
            return EXIT_RUNTIME;
        }
        daemon.signal_read = signal_fds[0];
        daemon.signal_write = signal_fds[1];
    }
    daemon.listener = socket(AF_UNIX, SOCK_STREAM, 0);
    if (daemon.listener < 0) {
        (void)close(daemon.signal_read);
        (void)close(daemon.signal_write);
        pthread_mutex_destroy(&daemon.mutex);
        return EXIT_RUNTIME;
    }
    (void)unlink(daemon.socket_path);
    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    (void)snprintf(address.sun_path, sizeof(address.sun_path), "%s",
                   daemon.socket_path);
    if (bind(daemon.listener, (struct sockaddr *)&address, sizeof(address)) !=
            0 ||
        listen(daemon.listener, daemon.max_clients) != 0 ||
        sigaction(SIGINT, &action, NULL) != 0 ||
        sigaction(SIGTERM, &action, NULL) != 0) {
        close(daemon.listener);
        close(daemon.signal_read);
        close(daemon.signal_write);
        unlink(daemon.socket_path);
        pthread_mutex_destroy(&daemon.mutex);
        return EXIT_RUNTIME;
    }
    g_daemon = &daemon;
    while (!daemon.shutting_down) {
        struct pollfd listener_fds[2] = {
            {.fd = daemon.listener, .events = POLLIN},
            {.fd = daemon.signal_read, .events = POLLIN},
        };
        int fd;
        int poll_result;

        reap_clients(&daemon);
        poll_result = poll(listener_fds, 2, -1);
        if (poll_result < 0 && errno == EINTR) {
            continue;
        }
        if (poll_result < 0 || listener_fds[1].revents != 0) {
            daemon.shutting_down = 1;
            continue;
        }
        if (listener_fds[0].revents == 0) {
            continue;
        }
        fd = accept(daemon.listener, NULL, NULL);
        if (fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        pthread_mutex_lock(&daemon.mutex);
        int slot = -1;
        int active = 0;
        for (int i = 0; i < daemon.max_clients; ++i) {
            if (daemon.clients[i].active) {
                ++active;
            } else if (slot < 0) {
                slot = i;
            }
        }
        if (active >= daemon.max_clients || slot < 0) {
            pthread_mutex_unlock(&daemon.mutex);
            send_line(fd, "info string error: max clients reached\n");
            close(fd);
            continue;
        }
        daemon.clients[slot].daemon = &daemon;
        daemon.clients[slot].fd = fd;
        daemon.clients[slot].active = true;
        daemon.clients[slot].started = false;
        if (pthread_create(&daemon.clients[slot].thread, NULL, client_main,
                           &daemon.clients[slot]) != 0) {
            daemon.clients[slot].active = false;
            pthread_mutex_unlock(&daemon.mutex);
            close(fd);
            continue;
        }
        daemon.clients[slot].started = true;
        pthread_mutex_unlock(&daemon.mutex);
    }
    daemon.shutting_down = 1;
    close(daemon.listener);
    close(daemon.signal_read);
    close(daemon.signal_write);
    for (int i = 0; i < daemon.max_clients; ++i) {
        if (daemon.clients[i].started) {
            (void)shutdown(daemon.clients[i].fd, SHUT_RDWR);
            (void)pthread_join(daemon.clients[i].thread, NULL);
            daemon.clients[i].started = false;
        }
    }
    unlink(daemon.socket_path);
    pthread_mutex_destroy(&daemon.mutex);
    g_daemon = NULL;
    return status;
}
