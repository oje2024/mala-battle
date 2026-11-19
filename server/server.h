#ifndef MALA_SERVER_H
#define MALA_SERVER_H

#define MAX_CLIENTS 4

// 플레이어 정보
typedef struct {
    int fd;         // Client socket
    int player_id;  // Player number (1~4) 최대 4명으로 구현
} Player;

#endif