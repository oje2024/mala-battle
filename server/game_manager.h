#ifndef MALA_GAME_MANAGER_H
#define MALA_GAME_MANAGER_H
#include "../game/game.h"
#include "server.h"
#include <time.h>

typedef struct {
    int running;
    uint32_t game_id;
    MalatangOrder order;
    MalatangProgress progress[MAX_CLIENTS];
    int finished[MAX_CLIENTS];
    struct timespec deadline;
    struct timespec first_finish;
    int has_winner;
} MalatangSession;

int game_manager_begin(MalatangSession *session, int count, uint32_t game_id);
int game_manager_question(const MalatangSession *session, char *out, size_t capacity);
IngredientStatus game_manager_submit(MalatangSession *session, int slot, const char *ingredient);
int game_manager_timed_out(const MalatangSession *session, struct timespec now);
int game_manager_tie_elapsed(const MalatangSession *session, struct timespec now);
#endif
