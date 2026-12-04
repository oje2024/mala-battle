#ifndef MALA_SCORE_H
#define MALA_SCORE_H
#include <stddef.h>
#include "server.h"

typedef struct {
    int points[MAX_CLIENTS];
} ScoreBoard;

void score_reset(ScoreBoard *board);
void score_add(ScoreBoard *board, int slot, int delta);
int score_format(const ScoreBoard *board, char *out, size_t capacity);
#endif
