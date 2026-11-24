#ifndef MALA_SERVER_H
#define MALA_SERVER_H

#include "../common/protocol.h"

#define MAX_CLIENTS 4

typedef struct {
    int fd;
    int player_id;
    int joined;
    ProtocolReader reader;
} Player;

#endif