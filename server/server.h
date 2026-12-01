#ifndef MALA_SERVER_H
#define MALA_SERVER_H

#define MAX_NICKNAME_BYTES 32

#include "../common/protocol.h"

#define MAX_CLIENTS 4

typedef struct {
    int fd;
    int player_id;
    int joined;
    int ready;
    int active;            // Participates in current match
    char nickname[MAX_NICKNAME_BYTES];
    ProtocolReader reader;
} Player;

typedef enum {
    STATE_LOBBY,
    STATE_PLAYING,
    STATE_SHIFT_BREAK,
    STATE_FINISHED
} ServerState;

#endif
