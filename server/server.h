#ifndef MALA_SERVER_H
#define MALA_SERVER_H
#include "../common/protocol.h"
#include "../common/game-rules.h"
#define MAX_CLIENTS MAX_PLAYERS
#define MAX_NICKNAME_BYTES 32
typedef enum {
    STATE_LOBBY,
    STATE_PLAYING,
    STATE_REACTION,     // 손님 반응 1.5초 표시 중
    STATE_SHIFT_BREAK,
    STATE_FINISHED
} ServerState;
typedef struct {
    int fd;
    int player_id;
    int joined;
    int ready;
    int active;
    char nickname[MAX_NICKNAME_BYTES];
    ProtocolReader reader;
} Player;
#endif
