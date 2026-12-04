/*
서버 메시지와 키보드 입력을 반복해서 확인하는 프로그램
*/

#include "client.h"

#include <arpa/inet.h>
#include <errno.h>
#include <locale.h>
#include <ncursesw/ncurses.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

int64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);

    return (int64_t)t.tv_sec * 1000
           + t.tv_nsec / 1000000;
}

static int connect_server(const char *ip, int port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);

    if (fd < 0)
        return -1;

    struct sockaddr_in addr = {0};

    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)port);

    if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1) {
        close(fd);
        errno = EINVAL;
        return -1;
    }

    if (connect(fd, (struct sockaddr *)&addr,
                sizeof(addr)) < 0) {
        close(fd);
        return -1;
    }

    return fd;
}

int client_send(ClientState *s,
                MessageType type,
                const char *payload)
{
    Message msg = {0};

    msg.type = type;
    msg.round = s->round;
    msg.game_id = s->game_id;

    if (type == MSG_JOIN ||
        type == MSG_READY ||
        type == MSG_START_REQUEST) {
        msg.round = 0;
        msg.game_id = 0;
    }

    snprintf(msg.payload, sizeof(msg.payload),
             "%s", payload);

    if (protocol_send(s->socket_fd, &msg) < 0) {
        s->connected = false;
        s->active_game = false;
        snprintf(s->status, sizeof(s->status),
                 "서버 전송 실패");
        return -1;
    }

    return 0;
}

static void parse_scores(ClientState *s,
                         const char *payload)
{
    char copy[MAX_PAYLOAD_SIZE];
    snprintf(copy, sizeof(copy), "%s", payload);

    char *data = strchr(copy, '|');

    if (!data)
        return;

    char *save = NULL;
    char *token = strtok_r(data + 1, ",", &save);

    while (token) {
        int id, score;

        if (sscanf(token, "%d:%d", &id, &score) == 2
            && id >= 1 && id <= UI_MAX_PLAYERS) {
            s->scores[id - 1] = score;
        }

        token = strtok_r(NULL, ",", &save);
    }
}

static void parse_participants(ClientState *s,
                               const char *payload)
{
    const char *data = strstr(payload, "PLAYERS=");

    if (!data)
        return;

    memset(s->participants, 0,
           sizeof(s->participants));

    char copy[256];
    snprintf(copy, sizeof(copy), "%s", data + 8);

    char *save = NULL;
    char *token = strtok_r(copy, ",", &save);

    while (token) {
        int id = atoi(token);

        if (id >= 1 && id <= UI_MAX_PLAYERS)
            s->participants[id - 1] = true;

        token = strtok_r(NULL, ",", &save);
    }
}

static void parse_ranking(ClientState *s,
                          const char *payload)
{
    s->ranking_count = 0;

    const char *data = strstr(payload, "RANKING=");

    if (!data)
        return;

    char copy[MAX_PAYLOAD_SIZE];
    snprintf(copy, sizeof(copy), "%s", data + 8);

    char *save = NULL;
    char *token = strtok_r(copy, ",", &save);

    while (token &&
           s->ranking_count < UI_MAX_PLAYERS) {

        RankEntry r;

        if (sscanf(token, "%d:%d:%d:%d",
                   &r.rank,
                   &r.player_id,
                   &r.shift_points,
                   &r.total_points) == 4) {

            s->ranking[s->ranking_count++] = r;

            if (r.player_id >= 1 &&
                r.player_id <= UI_MAX_PLAYERS)
                s->scores[r.player_id - 1]
                    = r.total_points;
        }

        token = strtok_r(NULL, ",", &save);
    }
}

static GameType parse_game_type(const char *name)
{
    if (!strcmp(name, "MALATANG_KO"))
        return GAME_MALATANG_KO;

    if (!strcmp(name, "MALATANG_EN"))
        return GAME_MALATANG_EN;

    if (!strcmp(name, "GUOBAOROU"))
        return GAME_GUOBAOROU;

    if (!strcmp(name, "CHINESE"))
        return GAME_CHINESE;

    if (!strcmp(name, "COMPLAINT"))
        return GAME_COMPLAINT;

    return 0;
}

static int parse_list(char *data,
                      char out[][128],
                      int capacity)
{
    if (!data)
        return 0;

    int count = 0;
    char *save = NULL;
    char *token = strtok_r(data, ",", &save);

    while (token && count < capacity) {
        snprintf(out[count], 128, "%s", token);
        count++;
        token = strtok_r(NULL, ",", &save);
    }

    return count;
}

static void parse_question(ClientState *s,
                           const char *payload)
{
    snprintf(s->question, sizeof(s->question),
             "%s", payload);

    char copy[MAX_PAYLOAD_SIZE];
    snprintf(copy, sizeof(copy), "%s", payload);

    char *save = NULL;
    char *kind = strtok_r(copy, "|", &save);

    if (!kind)
        return;

    s->game_type = parse_game_type(kind);
    s->active_game = false;
    s->submitted = false;

    input_clear(s);

    s->question_start_ms = now_ms();

    int limit_ms = 10000;

    if (s->game_type == GAME_MALATANG_KO ||
        s->game_type == GAME_MALATANG_EN) {

        s->ingredient_count = parse_list(
            strtok_r(NULL, "|", &save),
            s->ingredients,
            UI_MAX_INGREDIENTS);

        if (s->ingredient_count < 5)
            return;

        limit_ms = 10000
            + (s->ingredient_count - 5) * 1000;

        if (s->game_type == GAME_MALATANG_EN)
            limit_ms += 3000;
    }

    else if (s->game_type == GAME_GUOBAOROU) {

        s->fry_count = 0;

        char *sequence = strtok_r(NULL, "|", &save);
        char *interval = strtok_r(NULL, "|", &save);

        s->flash_ms = interval ? atoi(interval) : 850;

        if (s->flash_ms <= 0 || s->flash_ms > 10000)
            s->flash_ms = 850;

        if (!sequence)
            return;

        char *seq_save = NULL;
        char *token = strtok_r(sequence, ",", &seq_save);
        bool seen[UI_MAX_CELLS + 1] = {false};

        while (token && s->fry_count < UI_MAX_CELLS) {
            int cell = atoi(token);

            if (cell < 1 || cell > UI_MAX_CELLS ||
                seen[cell])
                return;

            seen[cell] = true;

            s->fry_sequence[s->fry_count++] = cell;
            token = strtok_r(NULL, ",", &seq_save);
        }

        if (s->fry_count != UI_MAX_CELLS || token)
            return;

        limit_ms = s->fry_count * s->flash_ms
                   + 10000;
    }

    else if (s->game_type == GAME_CHINESE) {

        char *words = strtok_r(NULL, "|", &save);
        char *options = strtok_r(NULL, "|", &save);

        if (parse_list(words, s->chinese_words, 3) != 3)
            return;

        if (parse_list(options, s->candidates, 4) != 4)
            return;

        limit_ms = 7000;
    }

    else if (s->game_type == GAME_COMPLAINT) {

        char *situation = strtok_r(NULL, "|", &save);

        if (!situation)
            return;

        snprintf(s->complaint,
                 sizeof(s->complaint),
                 "%s", situation);

        for (int i = 0; i < 3; i++) {
            char *option = strtok_r(NULL, "|", &save);

            if (!option)
                return;

            snprintf(s->choices[i],
                     sizeof(s->choices[i]),
                     "%s", option);
        }

        limit_ms = 8000;
    }

    else {
        return;
    }

    s->question_deadline_ms =
        s->question_start_ms + limit_ms;

    s->screen = SCREEN_GAME;
    s->active_game = true;

    snprintf(s->status, sizeof(s->status),
             "새로운 주문이 들어왔습니다!");
}

static void show_winners(ClientState *s,
                         const char *payload)
{
    char names[100] = "";

    if (!strncmp(payload, "WIN|", 4)) {

        char copy[128];
        snprintf(copy, sizeof(copy), "%s", payload + 4);

        char *save = NULL;
        char *token = strtok_r(copy, ",", &save);

        while (token) {
            int id = atoi(token);

            if (id >= 1 && id <= UI_MAX_PLAYERS) {
                size_t used = strlen(names);

                snprintf(names + used,
                         sizeof(names) - used,
                         "%sP%d",
                         used ? ", " : "", id);
            }

            token = strtok_r(NULL, ",", &save);
        }

        const char *result = "승리!";

        if (s->game_type == GAME_MALATANG_KO ||
            s->game_type == GAME_MALATANG_EN)
            result = "마라탕 완성!";

        else if (s->game_type == GAME_GUOBAOROU)
            result = "꿔바로우 완성!";

        snprintf(s->notice, sizeof(s->notice),
                 "%s - %s", names, result);

    } else {
        snprintf(s->notice, sizeof(s->notice),
                 "이번 게임의 승자가 없습니다.");
    }

    s->notice_until_ms = now_ms() + 2500;
}


static ReactionMood get_result_mood(
    const char *payload, int player_id)
{
    if (!strcmp(payload, "NO_WINNER"))
        return REACTION_FAIL;

    if (strncmp(payload, "WIN|", 4) != 0)
        return REACTION_NEUTRAL;

    char copy[MAX_PAYLOAD_SIZE];

    snprintf(copy, sizeof(copy),
             "%s", payload + 4);

    char *save = NULL;
    char *token = strtok_r(copy, ",", &save);

    while (token) {
        if (atoi(token) == player_id)
            return REACTION_SUCCESS;

        token = strtok_r(NULL, ",", &save);
    }

    return REACTION_FAIL;
}

static void receive_reaction(
    ClientState *s, const Message *msg)
{
    const char *payload = msg->payload;

    if (strncmp(payload, "REACTION|", 9) != 0)
        return;

    const char *text = strstr(payload, "|TEXT=");

    if (!text)
        return;

    int duration = 2200;

    const char *time =
        strstr(payload, "|DURATION_MS=");

    if (time && time < text) {
        long parsed = strtol(time + 13, NULL, 10);

        if (parsed > 0 && parsed <= 30000)
            duration = (int)parsed;
    }

    snprintf(s->reaction_text,
             sizeof(s->reaction_text),
             "%s", text + 6);

    s->reaction_duration_ms = duration;
    s->reaction_until_ms = now_ms() + duration;
    s->reaction_game_id = msg->game_id;

    s->reaction_mood = REACTION_NEUTRAL;

    if (s->last_result_game_id == msg->game_id)
        s->reaction_mood = s->last_result_mood;

    s->active_game = false;
    s->submitted = true;
    s->screen = SCREEN_REACTION;

    input_clear(s);

    snprintf(s->status, sizeof(s->status),
             "손님 반응 / 다음 주문 준비 중");
}


void client_handle_message(ClientState *s,
                           const Message *msg)
{
    switch (msg->type) {

    case MSG_WELCOME:
        sscanf(msg->payload,
               "PLAYER_ID=%d", &s->player_id);

        snprintf(s->status, sizeof(s->status),
                 "서버 접속 성공!");
        break;

    case MSG_READY:
        s->ready_pending = false;

        s->ready =
            !strcmp(msg->payload, "READY_OK");

        snprintf(s->status, sizeof(s->status),
                 "%s", s->ready
                 ? "준비 완료!"
                 : "준비 취소");
        break;

    case MSG_SHIFT_START:
        s->round = msg->round;
        s->game_id = 0;
        s->active_game = false;
        s->game_type = 0;
        s->shift_start_ms = now_ms();

        input_clear(s);
        parse_participants(s, msg->payload);

        if (s->player_id >= 1 &&
            s->player_id <= UI_MAX_PLAYERS &&
            !s->participants[s->player_id - 1]) {

            s->screen = SCREEN_SPECTATOR;

            snprintf(s->status, sizeof(s->status),
                     "이번 경기에는 참가하지 않습니다.");
        } else {
            s->screen = SCREEN_GAME;

            snprintf(s->status, sizeof(s->status),
                     "새로운 영업 시작!");
        }
        break;

    case MSG_GAME_START:
        s->reaction_text[0] = '\0';
        s->reaction_until_ms = 0;
        s->reaction_mood = REACTION_NEUTRAL;
        s->last_result_mood = REACTION_NEUTRAL;
        s->last_result_game_id = 0;
        s->question[0] = '\0';

        s->round = msg->round;
        s->game_id = msg->game_id;
        s->screen = SCREEN_GAME;

        s->game_type = parse_game_type(msg->payload);
        s->active_game = false;
        s->submitted = false;

        input_clear(s);
        break;

    case MSG_QUESTION:
    case MSG_EVENT_START:
        s->round = msg->round;
        s->game_id = msg->game_id;
        parse_question(s, msg->payload);
        break;

    case MSG_INGREDIENT_RESULT:

        if (!strcmp(msg->payload, "COMPLETE")) {
            s->submitted = true;

            snprintf(s->status, sizeof(s->status),
                     "주문 완성!");
        }
        else if (!strcmp(msg->payload, "ACCEPTED"))
            snprintf(s->status, sizeof(s->status),
                     "재료가 추가되었습니다.");

        else if (!strcmp(msg->payload, "EXHAUSTED"))
            snprintf(s->status, sizeof(s->status),
                     "이미 필요한 수량을 넣었습니다.");

        else
            snprintf(s->status, sizeof(s->status),
                     "주문에 없는 재료입니다.");
        break;

    case MSG_RESULT:

        if (!strcmp(msg->payload, "WRONG") &&
            s->game_type == GAME_GUOBAOROU) {
            s->submitted = false;
        } else {
            s->submitted = true;
        }

        snprintf(s->status, sizeof(s->status),
                 "%s",
                 !strcmp(msg->payload, "CORRECT")
                 ? "정답입니다!"
                 : !strcmp(msg->payload, "WRONG")
                 ? "오답입니다."
                 : "답안 제출 완료!");
        break;

    case MSG_CUSTOMER_REACTION:
        receive_reaction(s, msg);
        break;

    case MSG_MINIGAME_END:

        if (!s->chef_win_seen ||
            s->chef_win_game_id != msg->game_id ||
            s->chef_win_round != msg->round) {

            for (int i = 0; i < UI_MAX_PLAYERS; i++) {
                if (get_result_mood(msg->payload, i + 1)
                    == REACTION_SUCCESS) {

                    s->chef_wins[i]++;
                }
            }

            s->chef_win_seen = true;
            s->chef_win_game_id = msg->game_id;
            s->chef_win_round = msg->round;
        }

        s->last_result_mood =
            get_result_mood(msg->payload, s->player_id);

        s->last_result_game_id = msg->game_id;

        if (s->screen == SCREEN_REACTION &&
            s->reaction_game_id == msg->game_id) {
            s->reaction_mood = s->last_result_mood;
        }

        s->active_game = false;
        input_clear(s);
        show_winners(s, msg->payload);
        break;

    case MSG_SCORE_UPDATE:
        parse_scores(s, msg->payload);
        break;

    case MSG_SHIFT_END:
        s->round = msg->round;
        s->screen = SCREEN_BREAK;
        s->active_game = false;
        s->break_start_ms = now_ms();

        parse_ranking(s, msg->payload);
        input_clear(s);

        snprintf(s->status, sizeof(s->status),
                 "영업 종료!");
        break;

    case MSG_GAME_END:
        s->screen = SCREEN_FINAL;
        s->active_game = false;

        parse_scores(s, msg->payload);

        snprintf(s->status, sizeof(s->status),
                 "모든 영업이 종료되었습니다.");
        break;

    case MSG_ERROR:
        s->ready_pending = false;

        if (!strcmp(msg->payload, "INVALID_ANSWER") &&
            s->game_type != GAME_COMPLAINT)
            s->submitted = false;

        snprintf(s->status, sizeof(s->status),
                 "서버 알림: %.1700s", msg->payload);
        break;

    default:
        break;
    }
}

static void receive_messages(ClientState *s)
{
    unsigned char buffer[1024];

    ssize_t n = recv(s->socket_fd, buffer,
                     sizeof(buffer), MSG_DONTWAIT);

    if (n < 0 &&
        (errno == EAGAIN ||
         errno == EWOULDBLOCK ||
         errno == EINTR))
        return;

    if (n <= 0 ||
        protocol_reader_append(
            &s->reader, buffer, (size_t)n) < 0) {

        s->connected = false;
        s->active_game = false;

        snprintf(s->status, sizeof(s->status),
                 "서버 연결이 종료되었습니다.");
        return;
    }

    for (;;) {
        Message msg = {0};

        int result =
            protocol_reader_next(&s->reader, &msg);

        if (result == 0)
            break;

        if (result < 0) {
            s->connected = false;
            s->active_game = false;

            snprintf(s->status, sizeof(s->status),
                     "프로토콜 오류");
            break;
        }

        client_handle_message(s, &msg);
    }
}

int main(int argc, char *argv[])
{
    setlocale(LC_ALL, "");

    if (argc != 3) {
        fprintf(stderr,
                "Usage: %s <server-ip> <port>\n",
                argv[0]);
        return 1;
    }

    char *end;
    long port = strtol(argv[2], &end, 10);

    if (*end || port < 1 || port > 65535) {
        fprintf(stderr, "Invalid port\n");
        return 1;
    }

    ClientState s = {0};

    s.running = true;
    s.screen = SCREEN_LOBBY;

    printf("=== MALA BATTLE ===\n");
    printf("닉네임을 입력하세요: ");
    fflush(stdout);

    if (!fgets(s.nickname,
               sizeof(s.nickname), stdin))
        return 1;

    if (!strchr(s.nickname, '\n')) {
        fprintf(stderr, "닉네임이 너무 깁니다.\n");
        return 1;
    }

    s.nickname[strcspn(s.nickname, "\r\n")] = '\0';

    if (!s.nickname[0])
        strcpy(s.nickname, "Player");

    s.socket_fd = connect_server(argv[1], (int)port);

    if (s.socket_fd < 0) {
        perror("connect");
        return 1;
    }

    s.connected = true;
    protocol_reader_init(&s.reader);

    if (client_send(&s, MSG_JOIN, s.nickname) < 0) {
        close(s.socket_fd);
        return 1;
    }

    snprintf(s.status, sizeof(s.status),
             "서버 응답을 기다리는 중...");

    ui_init();

    while (s.running) {

        if (s.connected) {

            struct pollfd pfd = {
                .fd = s.socket_fd,
                .events = POLLIN
            };

            int result = poll(&pfd, 1, 0);

            if (result > 0 &&
                (pfd.revents &
                 (POLLIN | POLLHUP | POLLERR))) {
                receive_messages(&s);
            }

            if ((result < 0 && errno != EINTR) ||
                (result > 0 && (pfd.revents & POLLNVAL))) {

                s.connected = false;
                s.active_game = false;

                snprintf(s.status, sizeof(s.status),
                         "네트워크 오류");
            }
        }

        ui_draw(&s);

        wint_t key;
        int result = get_wch(&key);

        if (result != ERR)
            input_handle(&s, key,
                         result == KEY_CODE_YES);
    }

    ui_shutdown();
    close(s.socket_fd);

    printf("게임을 종료했습니다.\n");

    return 0;
}
