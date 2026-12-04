/*
이 파일의 역할: 클라이언트에서 사용하는 변수와 자료구조, 함수들을 공통으로 선언해 놓는 파일이야.

예를 들어 player_id는 서버에서 받은 플레이어 번호를 저장하고, screen은 현재 대기실인지 게임 중인지 저장해.

client.c, ui.c, input.c가 모두 이 헤더 파일을 참조할 거야.
*/



#ifndef MALA_BATTLE_CLIENT_H
#define MALA_BATTLE_CLIENT_H

#include "../common/protocol.h"
#include <stdbool.h>
#include <stdint.h>
#include <wchar.h>

#define UI_MAX_PLAYERS 4
#define UI_MAX_INGREDIENTS 13
#define UI_MAX_CELLS 9
#define INPUT_CAPACITY 128

typedef enum {
    SCREEN_LOBBY,
    SCREEN_GAME,
    SCREEN_BREAK,
    SCREEN_FINAL,
    SCREEN_SPECTATOR,
    SCREEN_REACTION
} ScreenType;

typedef enum {
    REACTION_NEUTRAL,
    REACTION_SUCCESS,
    REACTION_FAIL
} ReactionMood;

typedef struct {
    int rank;
    int player_id;
    int shift_points;
    int total_points;
} RankEntry;

typedef struct {
    int socket_fd;
    int player_id;
    int round;
    uint32_t game_id;

    bool connected;
    bool ready;
    bool ready_pending;
    bool running;
    bool active_game;
    bool submitted;

    ScreenType screen;
    GameType game_type;

    char nickname[64];
    char question[MAX_PAYLOAD_SIZE];
    char status[MAX_PAYLOAD_SIZE];
    char notice[256];

    int scores[UI_MAX_PLAYERS];
    bool participants[UI_MAX_PLAYERS];

    RankEntry ranking[UI_MAX_PLAYERS];
    int ranking_count;

    char ingredients[UI_MAX_INGREDIENTS][128];
    int ingredient_count;

    int fry_sequence[UI_MAX_CELLS];
    int fry_count;
    int flash_ms;

    char chinese_words[3][128];
    char candidates[4][128];

    char complaint[512];
    char choices[3][512];

    wchar_t input[INPUT_CAPACITY];
    size_t input_len;

    int64_t question_start_ms;
    int64_t question_deadline_ms;
    int64_t shift_start_ms;
    int64_t break_start_ms;
    int64_t notice_until_ms;

    char reaction_text[MAX_PAYLOAD_SIZE];

    int reaction_duration_ms;
    int64_t reaction_until_ms;

    ReactionMood reaction_mood;
    ReactionMood last_result_mood;

    uint32_t reaction_game_id;
    uint32_t last_result_game_id;

    int chef_wins[UI_MAX_PLAYERS];
    uint32_t chef_win_game_id;
    int chef_win_round;
    bool chef_win_seen;

    ProtocolReader reader;

} ClientState;

/* client.c */
int64_t now_ms(void);
int client_send(ClientState *state,
                MessageType type,
                const char *payload);
void client_handle_message(ClientState *state,
                           const Message *message);

/* ui.c */
void ui_init(void);
void ui_draw(const ClientState *state);
void ui_shutdown(void);

/* input.c */
void input_clear(ClientState *state);
void input_handle(ClientState *state,
                  wint_t key,
                  bool special);

#endif
