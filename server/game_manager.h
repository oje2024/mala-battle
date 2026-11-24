#ifndef MALA_GAME_MANAGER_H
#define MALA_GAME_MANAGER_H
#include "../game/game.h"
#include "server.h"
#include <time.h>

typedef struct {
    int running;
    GameType type;
    uint32_t game_id;
    MalatangOrder order;
    MalatangProgress progress[MAX_CLIENTS];
    GuobaorouPuzzle guobaorou;
    ChinesePuzzle chinese;
    ComplaintPuzzle complaint;
    int finished[MAX_CLIENTS];
    int correct_count[MAX_CLIENTS];
    struct timespec submit_time[MAX_CLIENTS];
    int complaint_first_slot;  // -1 until first valid answer
    int complaint_correct;
    struct timespec answer_opens;
    struct timespec deadline;
    struct timespec first_finish;
    int has_winner;
} GameSession;

int game_manager_begin(GameSession *session, uint32_t game_id);
int game_manager_question(const GameSession *session, char *out, size_t capacity);
IngredientStatus game_manager_submit_ingredient(GameSession *session, int slot, const char *ingredient);
int game_manager_submit_answer(GameSession *session, int slot, const char *answer);
int game_manager_timed_out(const GameSession *session, struct timespec now);
int game_manager_tie_elapsed(const GameSession *session, struct timespec now);
const char *game_manager_kind(GameType type);
int game_manager_winner(const GameSession *session, int slot);
#endif
