#define _POSIX_C_SOURCE 200809L

#include "server.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static volatile sig_atomic_t running = 1;

static void stop_server(int signo)
{
    (void)signo;
    running = 0;
}

static void remove_client(Player *player, fd_set *reads)
{
    if (player->fd >= 0) {
        printf("[DISCONNECT] Player %d (fd: %d)\n",
               player->player_id, player->fd);
        FD_CLR(player->fd, reads);
        close(player->fd);
        player->fd = -1;
        player->player_id = 0;
        player->joined = 0;
        protocol_reader_init(&player->reader);
    }
}

static int send_reply(int fd, MessageType type, const char *payload)
{
    Message reply = {0};
    reply.type = type;
    reply.round = SHIFT_LOBBY;
    reply.game_id = 0;
    snprintf(reply.payload, sizeof(reply.payload), "%s", payload);
    return protocol_send(fd, &reply);
}

static int handle_message(Player *player, const Message *message)
{
    if (message->type == MSG_JOIN) {
        if (player->joined) {
            return send_reply(player->fd, MSG_ERROR, "ALREADY_JOINED");
        }
        if (message->round != SHIFT_LOBBY || message->game_id != 0) {
            return send_reply(player->fd, MSG_ERROR, "INVALID_LOBBY_MESSAGE");
        }
        char info[64];
        snprintf(info, sizeof(info), "PLAYER_ID=%d", player->player_id);
        if (send_reply(player->fd, MSG_WELCOME, info) < 0)
            return -1;
        player->joined = 1;
        printf("[JOIN] Player %d joined the lobby\n", player->player_id);
        return 1;
    }

    if (!player->joined) {
        return send_reply(player->fd, MSG_ERROR, "JOIN_REQUIRED");
    }

    return send_reply(player->fd, MSG_ERROR, "NOT_IMPLEMENTED");
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return 1;
    }

    char *endptr;
    long port = strtol(argv[1], &endptr, 10);
    if (*endptr || port < 1 || port > 65535) {
        fprintf(stderr, "Invalid port\n");
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, stop_server);

    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        perror("socket");
        return 1;
    }

    int opt = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR,
                   &opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        close(listen_fd);
        return 1;
    }

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons((unsigned short)port);

    if (bind(listen_fd, (struct sockaddr *)&address,
             sizeof(address)) < 0 || listen(listen_fd, 5) < 0) {
        perror("bind/listen");
        close(listen_fd);
        return 1;
    }

    if (listen_fd >= FD_SETSIZE) {
        fprintf(stderr, "fd exceeds FD_SETSIZE\n");
        close(listen_fd);
        return 1;
    }

    Player players[MAX_CLIENTS];
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        players[i].fd = -1;
        players[i].player_id = 0;
        players[i].joined = 0;
        protocol_reader_init(&players[i].reader);
    }

    fd_set reads, ready;
    FD_ZERO(&reads);
    FD_SET(listen_fd, &reads);
    printf("[SERVER] Listening on port %ld\n", port);
    fflush(stdout);

    while (running) {
        ready = reads;
        int maxfd = listen_fd;
        for (int i = 0; i < MAX_CLIENTS; ++i) {
            if (players[i].fd > maxfd)
                maxfd = players[i].fd;
        }

        struct timeval timeout = {3, 0};
        int events = select(maxfd + 1, &ready, NULL, NULL, &timeout);
        if (events < 0) {
            if (errno == EINTR)
                continue;
            perror("select");
            break;
        }
        if (events == 0)
            continue;

        if (FD_ISSET(listen_fd, &ready)) {
            struct sockaddr_in peer;
            socklen_t plen = sizeof(peer);
            int fd = accept(listen_fd, (struct sockaddr *)&peer, &plen);
            if (fd < 0) {
                if (errno != EINTR)
                    perror("accept");
            } else if (fd >= FD_SETSIZE) {
                close(fd);
            } else {
                int slot = -1;
                for (int i = 0; i < MAX_CLIENTS; ++i) {
                    if (players[i].fd < 0) {
                        slot = i;
                        break;
                    }
                }
                if (slot < 0) {
                    printf("[SERVER] Server full (4 players)\n");
                    if (send_reply(fd, MSG_ERROR, "SERVER_FULL") < 0)
                        perror("send SERVER_FULL");
                    close(fd);
                } else {
                    players[slot].fd = fd;
                    players[slot].player_id = slot + 1;
                    players[slot].joined = 0;
                    protocol_reader_init(&players[slot].reader);
                    FD_SET(fd, &reads);
                    printf("[CONNECT] Player %d (fd: %d)\n",
                           players[slot].player_id, fd);
                }
            }
        }

        for (int i = 0; i < MAX_CLIENTS; ++i) {
            int fd = players[i].fd;
            if (fd < 0 || !FD_ISSET(fd, &ready))
                continue;

            unsigned char buffer[1024];
            ssize_t n = recv(fd, buffer, sizeof(buffer), 0);
            if (n == 0) {
                remove_client(&players[i], &reads);
            } else if (n < 0) {
                if (errno == EINTR || errno == EAGAIN ||
                    errno == EWOULDBLOCK)
                    continue;
                perror("recv");
                remove_client(&players[i], &reads);
            } else {
                if (protocol_reader_append(&players[i].reader,
                                           buffer, (size_t)n) < 0) {
                    perror("protocol_reader_append");
                    remove_client(&players[i], &reads);
                    continue;
                }

                for (;;) {
                    Message message = {0};
                    int result = protocol_reader_next(&players[i].reader,
                                                      &message);
                    if (result == 0)
                        break;
                    if (result < 0) {
                        perror("protocol_reader_next");
                        remove_client(&players[i], &reads);
                        break;
                    }
                    if (handle_message(&players[i], &message) < 0) {
                        perror("handle_message");
                        remove_client(&players[i], &reads);
                        break;
                    }
                }
            }
        }
        fflush(stdout);
    }

    for (int i = 0; i < MAX_CLIENTS; ++i)
        remove_client(&players[i], &reads);
    FD_CLR(listen_fd, &reads);
    close(listen_fd);
    printf("[SERVER] Server closed\n");
    return 0;
}