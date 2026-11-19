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

// Server running state
static volatile sig_atomic_t running = 1;

// Ctrl+C handler
static void stop_server(int signo)
{
    (void)signo;
    running = 0;
}

// Remove disconnected player
static void remove_client(Player *player, fd_set *reads)
{
    if (player->fd >= 0) {
        printf("[DISCONNECT] Player %d (fd: %d)\n",
               player->player_id, player->fd);

        FD_CLR(player->fd, reads);
        close(player->fd);

        player->fd = -1;
        player->player_id = 0;
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return 1;
    }

    // Check port number
    char *endptr;
    long port = strtol(argv[1], &endptr, 10);

    if (*endptr || port < 1 || port > 65535) {
        fprintf(stderr, "Invalid port\n");
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, stop_server);

    // 1. Create TCP socket
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        perror("socket");
        return 1;
    }

    // Allow port reuse
    int opt = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR,
                   &opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        close(listen_fd);
        return 1;
    }

    // 2. Set server address
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons((unsigned short)port);

    // 3. Bind and listen
    if (bind(listen_fd, (struct sockaddr *)&address,
             sizeof(address)) < 0 ||
        listen(listen_fd, 5) < 0) {
        perror("bind/listen");
        close(listen_fd);
        return 1;
    }

    if (listen_fd >= FD_SETSIZE) {
        fprintf(stderr, "fd exceeds FD_SETSIZE\n");
        close(listen_fd);
        return 1;
    }

    // 4. Initialize player list
    Player players[MAX_CLIENTS];

    for (int i = 0; i < MAX_CLIENTS; ++i) {
        players[i].fd = -1;
        players[i].player_id = 0;
    }

    // 5. Initialize select()
    fd_set reads, ready;
    FD_ZERO(&reads);
    FD_SET(listen_fd, &reads);

    printf("[SERVER] Listening on port %ld\n", port);
    fflush(stdout);

    // 6. Main server loop
    while (running) {
        ready = reads;

        int maxfd = listen_fd;
        for (int i = 0; i < MAX_CLIENTS; ++i) {
            if (players[i].fd > maxfd)
                maxfd = players[i].fd;
        }

        struct timeval timeout;
        timeout.tv_sec = 3;
        timeout.tv_usec = 0;

        int events = select(maxfd + 1, &ready,
                            NULL, NULL, &timeout);

        if (events < 0) {
            if (errno == EINTR)
                continue;

            perror("select");
            break;
        }

        if (events == 0)
            continue;

        // 7. Accept new client
        if (FD_ISSET(listen_fd, &ready)) {
            struct sockaddr_in peer;
            socklen_t plen = sizeof(peer);

            int fd = accept(listen_fd,
                            (struct sockaddr *)&peer,
                            &plen);

            if (fd < 0) {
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
                    close(fd);
                } else {
                    players[slot].fd = fd;
                    players[slot].player_id = slot + 1;

                    FD_SET(fd, &reads);

                    printf("[CONNECT] Player %d (fd: %d)\n",
                           players[slot].player_id, fd);
                }
            }
        }

        // 8. Check connected players
        for (int i = 0; i < MAX_CLIENTS; ++i) {
            int fd = players[i].fd;

            if (fd < 0 || !FD_ISSET(fd, &ready))
                continue;

            char buffer[1024];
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
                // STEP 1: Only test incoming data.
                // STEP 2: Decode messages using ProtocolReader.
                printf("[RECV] Player %d: %zd bytes\n",
                       players[i].player_id, n);
            }
        }

        fflush(stdout);
    }

    // 9. Close all sockets
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        remove_client(&players[i], &reads);
    }

    FD_CLR(listen_fd, &reads);
    close(listen_fd);

    printf("[SERVER] Server closed\n");

    return 0;
}