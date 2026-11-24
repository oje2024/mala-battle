#include "score.h"
#include <stdio.h>
#include <string.h>

void score_reset(ScoreBoard *board)
{
    if (board) memset(board, 0, sizeof(*board));
}
void score_add(ScoreBoard *board, int slot, int delta)
{
    if (board && slot >= 0 && slot < MAX_CLIENTS)
        board->points[slot] += delta;
}
int score_format(const ScoreBoard *board, char *out, size_t capacity)
{
    if (!board || !out || capacity == 0) return -1;
    int n = snprintf(out, capacity, "SCORES|1:%d,2:%d,3:%d,4:%d",
                     board->points[0], board->points[1],
                     board->points[2], board->points[3]);
    return n < 0 || (size_t)n >= capacity ? -1 : 0;
}
