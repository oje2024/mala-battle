#define _POSIX_C_SOURCE 200809L
#include "server.h"
#include "game_manager.h"
#include "score.h"
#include "../game/customer_reaction.h"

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
#include <time.h>

// Keeps the select()-based structure of mux_server.c.
static volatile sig_atomic_t running = 1;
static ScoreBoard scoreboard;
static struct timespec shift_deadline;
static struct timespec break_deadline;
static int shift_start_points[MAX_CLIENTS];
#define SHIFT_BREAK_SECONDS 5
#define CUSTOMER_REACTION_MS 1500
static struct timespec reaction_deadline;
static uint32_t next_game_id = 1;
static int current_shift = SHIFT_OPEN;

static struct timespec add_seconds(struct timespec t, int seconds)
{
    t.tv_sec += seconds;
    return t;
}
static struct timespec add_ms(struct timespec t, long ms)
{
    t.tv_sec += ms / 1000;
    t.tv_nsec += (ms % 1000) * 1000000L;

    if (t.tv_nsec >= 1000000000L) {
        ++t.tv_sec;
        t.tv_nsec -= 1000000000L;
    }

    return t;
}
static int time_reached(struct timespec now, struct timespec deadline)
{
    return now.tv_sec > deadline.tv_sec ||
        (now.tv_sec == deadline.tv_sec && now.tv_nsec >= deadline.tv_nsec);
}


static void stop_server(int signo)
{
    (void)signo;
    running = 0;
}

static void remove_client(Player *player, fd_set *reads)
{
    if (player->fd < 0)
        return;
    printf("[DISCONNECT] Player %d (fd: %d)\n",
           player->player_id, player->fd);
    FD_CLR(player->fd, reads);
    close(player->fd);
    player->fd = -1;
    player->player_id = 0;
    player->joined = 0;
    player->ready = 0;
    player->active = 0;
    player->nickname[0] = '\0';
    protocol_reader_init(&player->reader);
}

static int send_reply(int fd, MessageType type, int round,
                      const char *payload)
{
    Message reply = {0};
    reply.type = type;
    reply.round = round;
    reply.game_id = 0;
    snprintf(reply.payload, sizeof(reply.payload), "%s", payload);
    return protocol_send(fd, &reply);
}

static int broadcast_game(Player players[], fd_set *reads,
                          MessageType type, int round, uint32_t game_id,
                          const char *payload)
{
    Message msg = {0};
    msg.type = type;
    msg.round = round;
    msg.game_id = game_id;
    snprintf(msg.payload, sizeof(msg.payload), "%s", payload);
    int delivered = 0;
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        if (players[i].fd < 0 || !players[i].active)
            continue;
        if (protocol_send(players[i].fd, &msg) < 0) {
            perror("broadcast");
            remove_client(&players[i], reads);
        } else {
            ++delivered;
        }
    }
    return delivered;
}

static int send_game_reply(int fd, MessageType type, int round,
                           uint32_t game_id, const char *payload)
{
    Message msg = {0};
    msg.type = type;
    msg.round = round;
    msg.game_id = game_id;
    snprintf(msg.payload, sizeof(msg.payload), "%s", payload);
    return protocol_send(fd, &msg);
}

static int count_joined(const Player players[])
{
    int n = 0;
    for (int i = 0; i < MAX_CLIENTS; ++i)
        if (players[i].fd >= 0 && players[i].joined)
            ++n;
    return n;
}

static int count_ready(const Player players[])
{
    int n = 0;
    for (int i = 0; i < MAX_CLIENTS; ++i)
        if (players[i].fd >= 0 && players[i].joined && players[i].ready)
            ++n;
    return n;
}

// Nicknames are UTF-8, 1-12 Unicode scalar values, up to 31 bytes.
// ASCII permits letters, numbers, spaces, '_' and '-'. Delimiters
// used in the lobby protocol are intentionally not allowed.
static int nickname_valid(const char *name)
{
    size_t len = strlen(name);
    if (len == 0 || len >= MAX_NICKNAME_BYTES ||
        name[0] == ' ' || name[len - 1] == ' ')
        return 0;

    size_t chars = 0;
    for (size_t i = 0; i < len;) {
        unsigned char first = (unsigned char)name[i];
        size_t n = 0;
        if (first < 0x80) {
            if (!((first >= 'A' && first <= 'Z') ||
                  (first >= 'a' && first <= 'z') ||
                  (first >= '0' && first <= '9') ||
                  first == '_' || first == '-' || first == ' '))
                return 0;
            n = 1;
        } else if (first >= 0xC2 && first <= 0xDF) {
            n = 2;
        } else if (first >= 0xE0 && first <= 0xEF) {
            n = 3;
        } else if (first >= 0xF0 && first <= 0xF4) {
            n = 4;
        } else {
            return 0;
        }
        if (i + n > len) return 0;
        for (size_t j = 1; j < n; ++j) {
            unsigned char c = (unsigned char)name[i + j];
            if (c < 0x80 || c > 0xBF) return 0;
        }
        // Reject overlong sequences, surrogate codepoints and values > U+10FFFF.
        if (n == 3 && ((first == 0xE0 && (unsigned char)name[i + 1] < 0xA0) ||
                       (first == 0xED && (unsigned char)name[i + 1] >= 0xA0)))
            return 0;
        if (n == 4 && ((first == 0xF0 && (unsigned char)name[i + 1] < 0x90) ||
                       (first == 0xF4 && (unsigned char)name[i + 1] > 0x8F)))
            return 0;
        i += n;
        if (++chars > 12) return 0;
    }
    return 1;
}

static int nickname_taken(const Player players[], int current,
                          const char *nickname)
{
    for (int i = 0; i < MAX_CLIENTS; ++i)
        if (i != current && players[i].fd >= 0 && players[i].joined &&
            strcmp(players[i].nickname, nickname) == 0)
            return 1;
    return 0;
}

// Share the authoritative list of joined players and READY flags.
// Payload: LOBBY|COUNT=2|PLAYERS=1:마라탕장인:1,2:Player2:0
static void broadcast_lobby_state(Player players[], fd_set *reads)
{
    char payload[MAX_PAYLOAD_SIZE];
    int used = snprintf(payload, sizeof(payload),
                        "LOBBY|COUNT=%d|PLAYERS=", count_joined(players));
    if (used < 0 || (size_t)used >= sizeof(payload)) return;

    int added = 0;
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        if (players[i].fd < 0 || !players[i].joined) continue;
        int n = snprintf(payload + used, sizeof(payload) - (size_t)used,
                         "%s%d:%s:%d", added ? "," : "",
                         players[i].player_id, players[i].nickname,
                         players[i].ready);
        if (n < 0 || (size_t)n >= sizeof(payload) - (size_t)used) return;
        used += n;
        ++added;
    }

    for (int i = 0; i < MAX_CLIENTS; ++i) {
        if (players[i].fd < 0 || !players[i].joined) continue;
        if (send_reply(players[i].fd, MSG_LOBBY_STATE,
                       SHIFT_LOBBY, payload) < 0)
            remove_client(&players[i], reads);
    }
}

// Send a countdown snapshot based on the server's monotonic deadlines.
// Clients display a local countdown; server remains authoritative.
static void broadcast_timer(Player players[], fd_set *reads,
                            const char *phase, struct timespec deadline,
                            uint32_t game_id, int display_ms)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) return;
    long long remaining_ns =
        (long long)(deadline.tv_sec - now.tv_sec) * 1000000000LL +
        (long long)(deadline.tv_nsec - now.tv_nsec);
    long long remaining_ms = remaining_ns > 0 ? remaining_ns / 1000000LL : 0;
    char payload[128];
    snprintf(payload, sizeof(payload),
             "PHASE=%s|REMAINING_MS=%lld|DISPLAY_MS=%d",
             phase, remaining_ms, display_ms);
    broadcast_game(players, reads, MSG_TIMER_SYNC,
                   current_shift, game_id, payload);
}

static void begin_minigame(Player players[], fd_set *reads,
                           GameSession *session)
{
    if (game_manager_begin(session, next_game_id++) < 0) {
        perror("game_manager_begin");
        return;
    }
    char question[MAX_PAYLOAD_SIZE];
    if (game_manager_question(session, question, sizeof(question)) < 0) {
        perror("game_manager_question");
        session->running = 0;
        return;
    }
    const char *kind = game_manager_kind(session->type);
    broadcast_game(players, reads, MSG_GAME_START, current_shift,
                   session->game_id, kind);
    broadcast_game(players, reads,
                   session->type == GAME_COMPLAINT ? MSG_EVENT_START : MSG_QUESTION,
                   current_shift, session->game_id, question);
    int display_ms = session->type == GAME_GUOBAOROU ?
                     GUOBAOROU_CELL_COUNT * GUOBAOROU_FLASH_MS : 0;
    broadcast_timer(players, reads, "MINIGAME", session->deadline,
                    session->game_id, display_ms);
    printf("[MINIGAME] %s game_id=%u shift=%d\n",
           kind, session->game_id, current_shift);
}

static void start_match(Player players[], fd_set *reads,
                        ServerState *state, GameSession *session)
{
    char payload[MAX_PAYLOAD_SIZE];
    size_t used = (size_t)snprintf(payload, sizeof(payload), "OPEN|PLAYERS=");
    int count = 0;
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        players[i].active = players[i].fd >= 0 &&
                            players[i].joined && players[i].ready;
        if (players[i].active) {
            int n = snprintf(payload + used, sizeof(payload) - used,
                             "%s%d", count ? "," : "", players[i].player_id);
            if (n < 0 || (size_t)n >= sizeof(payload) - used) return;
            used += (size_t)n;
            ++count;
        }
    }
    current_shift = SHIFT_OPEN;
    for (int i = 0; i < MAX_CLIENTS; ++i)
        shift_start_points[i] = scoreboard.points[i];
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) return;
    shift_deadline = add_seconds(now, SHIFT_SECONDS);
    *state = STATE_PLAYING;
    printf("[SHIFT] OPEN with %d players\n", count);
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        if (players[i].fd >= 0 && players[i].joined &&
            send_reply(players[i].fd, MSG_SHIFT_START, SHIFT_OPEN, payload) < 0)
            remove_client(&players[i], reads);
    }
    broadcast_timer(players, reads, "SHIFT", shift_deadline, 0, 0);
    begin_minigame(players, reads, session);
}

// A shift ranks players by the points earned *during this shift*.
// Ties share a rank (competition ranking: 1,1,3).
// Payload format:
// SHIFT_FINISHED|RANKING=rank:player_id:shift_points:total_points,...
static void format_shift_ranking(const Player players[],
                                 char out[MAX_PAYLOAD_SIZE])
{
    int order[MAX_CLIENTS], count = 0;
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        if (players[i].active) order[count++] = i;
    }
    for (int i = 0; i < count; ++i) {
        for (int j = i + 1; j < count; ++j) {
            int a = order[i], b = order[j];
            int da = scoreboard.points[a] - shift_start_points[a];
            int db = scoreboard.points[b] - shift_start_points[b];
            if (db > da || (db == da && b < a)) {
                int temp = order[i]; order[i] = order[j]; order[j] = temp;
            }
        }
    }
    size_t used = (size_t)snprintf(out, MAX_PAYLOAD_SIZE,
                                   "SHIFT_FINISHED|RANKING=");
    int previous_score = 0, rank = 0;
    for (int i = 0; i < count; ++i) {
        int slot = order[i];
        int shift_score = scoreboard.points[slot] - shift_start_points[slot];
        if (i == 0 || shift_score != previous_score) rank = i + 1;
        int n = snprintf(out + used, MAX_PAYLOAD_SIZE - used,
                         "%s%d:%d:%d:%d", i ? "," : "", rank,
                         players[slot].player_id, shift_score,
                         scoreboard.points[slot]);
        if (n < 0 || (size_t)n >= MAX_PAYLOAD_SIZE - used) break;
        used += (size_t)n;
        previous_score = shift_score;
    }
}

static void begin_next_shift(Player players[], fd_set *reads,
                             ServerState *state, GameSession *session,
                             struct timespec now)
{
    ++current_shift;
    const char *name = current_shift == SHIFT_MIDDLE ? "MIDDLE" : "CLOSE";
    for (int i = 0; i < MAX_CLIENTS; ++i)
        shift_start_points[i] = scoreboard.points[i];
    shift_deadline = add_seconds(now, SHIFT_SECONDS);
    *state = STATE_PLAYING;
    broadcast_game(players, reads, MSG_SHIFT_START, current_shift, 0, name);
    broadcast_timer(players, reads, "SHIFT", shift_deadline, 0, 0);
    printf("[SHIFT] %s started after break\n", name);
    begin_minigame(players, reads, session);
}


static void finish_reaction(Player players[], fd_set *reads,
                            ServerState *state, GameSession *session)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0)
        return;

    // 아직 영업시간이 남았으면 다음 미니게임 시작
    if (!time_reached(now, shift_deadline)) {
        *state = STATE_PLAYING;
        begin_minigame(players, reads, session);
        return;
    }

    // 영업시간이 끝났다면 라운드 순위 발표
    char ranking[MAX_PAYLOAD_SIZE];
    format_shift_ranking(players, ranking);

    broadcast_game(players, reads, MSG_SHIFT_END,
                   current_shift, 0, ranking);

    printf("[SHIFT] %d completed: %s\n",
           current_shift, ranking);

    if (current_shift < SHIFT_CLOSE) {
        // 다음 영업 전 기존 5초 휴식
        break_deadline = add_seconds(now, SHIFT_BREAK_SECONDS);
        *state = STATE_SHIFT_BREAK;

        broadcast_timer(players, reads, "BREAK",
                        break_deadline, 0, 0);

        printf("[SHIFT] 5-second break before next shift\n");
    } else {
        // 마지막 영업 종료
        char points[100];
        if (score_format(&scoreboard, points, sizeof(points)) < 0)
            return;

        broadcast_game(players, reads, MSG_GAME_END,
                       current_shift, 0, points);

        *state = STATE_FINISHED;
        printf("[GAME] Finished %s\n", points);
    }
}


// Every player receives a reaction reflecting their own win/loss.
// The next order is not sent until the 1500 ms reaction state finishes.
static void broadcast_customer_reactions(Player players[], fd_set *reads,
                                         const GameSession *session)
{
    CustomerReactionGame game;
    switch (session->type) {
        case GAME_MALATANG_KO:
        case GAME_MALATANG_EN: game = REACTION_MALATANG; break;
        case GAME_GUOBAOROU: game = REACTION_GUOBAOROU; break;
        case GAME_CHINESE: game = REACTION_CHINESE; break;
        case GAME_COMPLAINT: game = REACTION_COMPLAINT; break;
        default: return;
    }

    for (int i = 0; i < MAX_CLIENTS; ++i) {
        if (players[i].fd < 0 || !players[i].active) continue;
        CustomerReactionResult result = game_manager_winner(session, i)
                                      ? REACTION_SUCCESS : REACTION_FAILURE;
        const char *line = customer_reaction_get(game, result);
        if (!line) line = "";
        char payload[MAX_PAYLOAD_SIZE];
        int n = snprintf(payload, sizeof(payload),
                         "REACTION|DURATION_MS=%d|TEXT=%s",
                         CUSTOMER_REACTION_MS, line);
        if (n < 0 || (size_t)n >= sizeof(payload)) continue;
        if (send_game_reply(players[i].fd, MSG_CUSTOMER_REACTION,
                            current_shift, session->game_id, payload) < 0) {
            remove_client(&players[i], reads);
        }
    }
}

static void finish_minigame(Player players[], fd_set *reads,
                            ServerState *state, GameSession *session)
{
    char winner[80] = "NO_WINNER";
    size_t used = 0;
    int winners = 0;
    if (session->type == GAME_COMPLAINT &&
        session->complaint_first_slot >= 0 && !session->complaint_correct) {
        for (int i = 0; i < MAX_CLIENTS; ++i)
            if (players[i].active)
                score_add(&scoreboard, i, POINT_COMPLAINT_WRONG_ALL);
    }
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        if (players[i].active && players[i].fd >= 0 &&
            game_manager_winner(session, i)) {
            if (!winners) used = (size_t)snprintf(winner, sizeof(winner), "WIN|");
            int n = snprintf(winner + used, sizeof(winner) - used,
                             "%s%d", winners ? "," : "", players[i].player_id);
            if (n > 0 && (size_t)n < sizeof(winner) - used) used += (size_t)n;
            score_add(&scoreboard, i, POINT_WIN);
            ++winners;
        }
    }
    session->running = 0;
    broadcast_game(players, reads, MSG_MINIGAME_END, current_shift,
                   session->game_id, winner);
    char points[100];
    if (score_format(&scoreboard, points, sizeof(points)) < 0) return;
    broadcast_game(players, reads, MSG_SCORE_UPDATE, current_shift,
                   session->game_id, points);
    printf("[MINIGAME] %s %s\n", winner, points);

    broadcast_customer_reactions(players, reads, session);

    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0)
        return;

    // Do not start the next minigame (or finish the shift) yet.
    reaction_deadline = add_ms(now, CUSTOMER_REACTION_MS);
    *state = STATE_REACTION;
}

static int handle_message(Player players[], int idx, fd_set *reads,
                          ServerState *state, GameSession *session,
                          const Message *message)
{
    Player *player = &players[idx];

    if (message->type == MSG_JOIN) {
        if (*state != STATE_LOBBY)
            return send_reply(player->fd, MSG_ERROR, SHIFT_LOBBY,
                              "GAME_ALREADY_STARTED");
        if (player->joined)
            return send_reply(player->fd, MSG_ERROR, SHIFT_LOBBY,
                              "ALREADY_JOINED");
        if (message->round != SHIFT_LOBBY || message->game_id != 0)
            return send_reply(player->fd, MSG_ERROR, SHIFT_LOBBY,
                              "INVALID_LOBBY_MESSAGE");
        // Legacy empty JOIN is accepted for old manual clients and tests.
        // New UIs should send the chosen nickname directly as JOIN payload.
        char requested[MAX_NICKNAME_BYTES];
        if (message->payload[0] == '\0') {
            snprintf(requested, sizeof(requested),
                     "Player%d", player->player_id);
        } else {
            size_t len = strlen(message->payload);
            if (len >= sizeof(requested))
                return send_reply(player->fd, MSG_ERROR, SHIFT_LOBBY,
                                  "INVALID_NICKNAME");
            memcpy(requested, message->payload, len + 1);
        }
        if (!nickname_valid(requested))
            return send_reply(player->fd, MSG_ERROR, SHIFT_LOBBY,
                              "INVALID_NICKNAME");
        if (nickname_taken(players, idx, requested))
            return send_reply(player->fd, MSG_ERROR, SHIFT_LOBBY,
                              "NICKNAME_TAKEN");
        snprintf(player->nickname, sizeof(player->nickname), "%s", requested);
        char info[64];
        snprintf(info, sizeof(info), "PLAYER_ID=%d", player->player_id);
        if (send_reply(player->fd, MSG_WELCOME, SHIFT_LOBBY, info) < 0)
            return -1;
        player->joined = 1;
        printf("[JOIN] Player %d joined\n", player->player_id);
        broadcast_lobby_state(players, reads);
        return 1;
    }

    if (!player->joined)
        return send_reply(player->fd, MSG_ERROR, SHIFT_LOBBY,
                          "JOIN_REQUIRED");

    if (message->type == MSG_READY ||
        message->type == MSG_START_REQUEST) {
        if (*state != STATE_LOBBY)
            return send_reply(player->fd, MSG_ERROR, SHIFT_LOBBY,
                              "GAME_ALREADY_STARTED");
        if (message->round != SHIFT_LOBBY || message->game_id != 0)
            return send_reply(player->fd, MSG_ERROR, SHIFT_LOBBY,
                              "INVALID_LOBBY_MESSAGE");

        if (message->type == MSG_READY) {
            if (strcmp(message->payload, "READY") == 0)
                player->ready = 1;
            else if (strcmp(message->payload, "UNREADY") == 0)
                player->ready = 0;
            else
                return send_reply(player->fd, MSG_ERROR, SHIFT_LOBBY,
                                  "INVALID_READY");

            printf("[READY] Player %d: %s (%d/%d)\n",
                   player->player_id, player->ready ? "READY" : "UNREADY",
                   count_ready(players), count_joined(players));
            if (send_reply(player->fd, MSG_READY, SHIFT_LOBBY,
                           player->ready ? "READY_OK" : "UNREADY_OK") < 0)
                return -1;
            broadcast_lobby_state(players, reads);

            int joined = count_joined(players);
            if (joined >= 2 && count_ready(players) == joined)
                start_match(players, reads, state, session);
            return 1;
        }

        // Manual start request: only a READY player may initiate it.
        if (strcmp(message->payload, "START") != 0)
            return send_reply(player->fd, MSG_ERROR, SHIFT_LOBBY,
                              "INVALID_START_REQUEST");
        if (!player->ready)
            return send_reply(player->fd, MSG_ERROR, SHIFT_LOBBY,
                              "NOT_READY");
        if (count_ready(players) < 2)
            return send_reply(player->fd, MSG_ERROR, SHIFT_LOBBY,
                              "NEED_TWO_READY");
        start_match(players, reads, state, session);
        return 1;
    }

    if (message->type == MSG_INGREDIENT_SUBMIT || message->type == MSG_ANSWER) {
        if (*state != STATE_PLAYING || !session->running)
            return send_reply(player->fd, MSG_ERROR, SHIFT_LOBBY,
                              "NO_ACTIVE_MINIGAME");
        if (!player->active)
            return send_game_reply(player->fd, MSG_ERROR, current_shift,
                                   session->game_id, "NOT_PARTICIPATING");
        if (message->round != current_shift ||
            message->game_id != session->game_id)
            return send_game_reply(player->fd, MSG_ERROR, current_shift,
                                   session->game_id, "STALE_GAME_ID_OR_ROUND");
        if (session->finished[idx])
            return send_game_reply(player->fd, MSG_ERROR, current_shift,
                                   session->game_id, "ALREADY_COMPLETED");
        struct timespec now;
        if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) return -1;
        if (game_manager_timed_out(session, now) ||
            game_manager_tie_elapsed(session, now))
            return send_game_reply(player->fd, MSG_ERROR, current_shift,
                                   session->game_id, "MINIGAME_CLOSED");
        if (message->type == MSG_INGREDIENT_SUBMIT) {
            if (session->type != GAME_MALATANG_KO &&
                session->type != GAME_MALATANG_EN)
                return send_game_reply(player->fd, MSG_ERROR, current_shift,
                                       session->game_id, "WRONG_MESSAGE_TYPE");
            IngredientStatus result = game_manager_submit_ingredient(
                session, idx, message->payload);
            const char *status = result == INGREDIENT_COMPLETE ? "COMPLETE" :
                                 result == INGREDIENT_ACCEPTED ? "ACCEPTED" :
                                 result == INGREDIENT_EXHAUSTED ? "EXHAUSTED" :
                                 "INVALID";
            if (send_game_reply(player->fd, MSG_INGREDIENT_RESULT,
                                current_shift, session->game_id, status) < 0)
                return -1;
        } else {
            if (session->type == GAME_MALATANG_KO || session->type == GAME_MALATANG_EN)
                return send_game_reply(player->fd, MSG_ERROR, current_shift,
                                       session->game_id, "WRONG_MESSAGE_TYPE");
            int result = game_manager_submit_answer(session, idx, message->payload);
            if (result < 0)
                return send_game_reply(player->fd, MSG_ERROR, current_shift,
                                       session->game_id, "INVALID_ANSWER");
            const char *status = session->type == GAME_CHINESE ? "SUBMITTED" :
                                 result ? "CORRECT" : "WRONG";
            if (send_game_reply(player->fd, MSG_RESULT,
                                current_shift, session->game_id, status) < 0)
                return -1;
        }
        return 1;
    }

    return send_reply(player->fd, MSG_ERROR, SHIFT_LOBBY,
                      "NOT_IMPLEMENTED");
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
    if (listen_fd < 0) { perror("socket"); return 1; }
    int opt = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR,
                   &opt, sizeof(opt)) < 0) {
        perror("setsockopt"); close(listen_fd); return 1;
    }

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons((unsigned short)port);
    if (bind(listen_fd, (struct sockaddr *)&address,
             sizeof(address)) < 0 || listen(listen_fd, 5) < 0) {
        perror("bind/listen"); close(listen_fd); return 1;
    }
    if (listen_fd >= FD_SETSIZE) {
        fprintf(stderr, "fd exceeds FD_SETSIZE\n");
        close(listen_fd); return 1;
    }

    Player players[MAX_CLIENTS];
    for (int i = 0; i < MAX_CLIENTS; ++i) {
        players[i].fd = -1;
        players[i].player_id = 0;
        players[i].joined = 0;
        players[i].ready = 0;
        players[i].active = 0;
        players[i].nickname[0] = '\0';
        protocol_reader_init(&players[i].reader);
    }
    score_reset(&scoreboard);
    ServerState state = STATE_LOBBY;
    GameSession session = {0};
    fd_set reads, ready;
    FD_ZERO(&reads);
    FD_SET(listen_fd, &reads);
    printf("[SERVER] Listening on port %ld\n", port);
    fflush(stdout);

    while (running) {
        ready = reads;
        int maxfd = listen_fd;
        for (int i = 0; i < MAX_CLIENTS; ++i)
            if (players[i].fd > maxfd)
                maxfd = players[i].fd;
        // Check deadlines even without incoming socket data.
        struct timeval timeout = {0, 20000};
        int events = select(maxfd + 1, &ready, NULL, NULL, &timeout);
        if (events < 0) {
            if (errno == EINTR) continue;
            perror("select"); break;
        }
        if (state == STATE_REACTION) {
            struct timespec now;

            if (clock_gettime(CLOCK_MONOTONIC, &now) == 0 &&
                time_reached(now, reaction_deadline)) {

                finish_reaction(players, &reads, &state, &session);
            }
        }
        if (state == STATE_SHIFT_BREAK) {
            struct timespec now;
            if (clock_gettime(CLOCK_MONOTONIC, &now) == 0 &&
                time_reached(now, break_deadline)) {
                begin_next_shift(players, &reads, &state, &session, now);
            }
        }
        if (state == STATE_PLAYING && session.running) {
            struct timespec now;
            if (clock_gettime(CLOCK_MONOTONIC, &now) == 0) {
                int done = 0;
                if (session.type == GAME_COMPLAINT && session.complaint_first_slot >= 0)
                    done = 1;
                else if (session.type == GAME_CHINESE) {
                    done = 1;
                    for (int i=0;i<MAX_CLIENTS;i++)
                        if (players[i].active && players[i].fd >= 0 && !session.finished[i])
                            done = 0;
                } else if (game_manager_tie_elapsed(&session, now)) done = 1;
                if (done || game_manager_timed_out(&session, now))
                    finish_minigame(players, &reads, &state, &session);
            }
        }
        if (events == 0) continue;

        if (FD_ISSET(listen_fd, &ready)) {
            struct sockaddr_in peer;
            socklen_t plen = sizeof(peer);
            int fd = accept(listen_fd, (struct sockaddr *)&peer, &plen);
            if (fd < 0) {
                if (errno != EINTR) perror("accept");
            } else if (fd >= FD_SETSIZE) {
                close(fd);
            } else if (state != STATE_LOBBY) {
                if (send_reply(fd, MSG_ERROR, SHIFT_LOBBY,
                               "GAME_ALREADY_STARTED") < 0)
                    perror("send GAME_ALREADY_STARTED");
                close(fd);
            } else {
                int slot = -1;
                for (int i = 0; i < MAX_CLIENTS; ++i)
                    if (players[i].fd < 0) { slot = i; break; }
                if (slot < 0) {
                    printf("[SERVER] Server full (4 players)\n");
                    if (send_reply(fd, MSG_ERROR, SHIFT_LOBBY,
                                   "SERVER_FULL") < 0)
                        perror("send SERVER_FULL");
                    close(fd);
                } else {
                    players[slot].fd = fd;
                    players[slot].player_id = slot + 1;
                    players[slot].joined = 0;
                    players[slot].ready = 0;
                    players[slot].active = 0;
                    players[slot].nickname[0] = '\0';
                    protocol_reader_init(&players[slot].reader);
                    FD_SET(fd, &reads);
                    printf("[CONNECT] Player %d (fd: %d)\n",
                           players[slot].player_id, fd);
                }
            }
        }

        int joined_before_io[MAX_CLIENTS];
        for (int i = 0; i < MAX_CLIENTS; ++i)
            joined_before_io[i] = players[i].joined;

        for (int i = 0; i < MAX_CLIENTS; ++i) {
            int fd = players[i].fd;
            if (fd < 0 || !FD_ISSET(fd, &ready)) continue;
            unsigned char buffer[1024];
            ssize_t n = recv(fd, buffer, sizeof(buffer), 0);
            if (n == 0) {
                remove_client(&players[i], &reads);
            } else if (n < 0) {
                if (errno == EINTR || errno == EAGAIN ||
                    errno == EWOULDBLOCK) continue;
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
                    if (result == 0) break;
                    if (result < 0) {
                        perror("protocol_reader_next");
                        remove_client(&players[i], &reads);
                        break;
                    }
                    if (handle_message(players, i, &reads,
                                       &state, &session, &message) < 0) {
                        perror("handle_message");
                        remove_client(&players[i], &reads);
                        break;
                    }
                }
            }
        }
        if (state == STATE_LOBBY) {
            int lost_joined = 0;
            for (int i = 0; i < MAX_CLIENTS; ++i) {
                if (joined_before_io[i] && !players[i].joined)
                    lost_joined = 1;
            }
            if (lost_joined) broadcast_lobby_state(players, &reads);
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