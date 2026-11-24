#define _POSIX_C_SOURCE 200809L
#include "game_manager.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

static struct timespec plus_ms(struct timespec t, long ms)
{
    t.tv_sec += ms / 1000;
    t.tv_nsec += (ms % 1000) * 1000000L;
    if (t.tv_nsec >= 1000000000L) { ++t.tv_sec; t.tv_nsec -= 1000000000L; }
    return t;
}
static int reached(struct timespec now, struct timespec deadline)
{
    return now.tv_sec > deadline.tv_sec ||
           (now.tv_sec == deadline.tv_sec && now.tv_nsec >= deadline.tv_nsec);
}

int game_manager_begin(MalatangSession *session, int count, uint32_t game_id)
{
    if (!session) { errno = EINVAL; return -1; }
    memset(session, 0, sizeof(*session));
    if (malatang_generate(&session->order, GAME_MALATANG_KO, count) < 0)
        return -1;
    session->game_id = game_id;
    session->running = 1;
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) return -1;
    session->deadline = plus_ms(now, malatang_time_limit(count)*1000L);
    for (int i = 0; i < MAX_CLIENTS; ++i)
        malatang_progress_reset(&session->progress[i]);
    return 0;
}

int game_manager_question(const MalatangSession *session, char *out, size_t capacity)
{
    if (!session || !out || capacity == 0 || !session->running) {
        errno = EINVAL; return -1;
    }
    int n = snprintf(out, capacity, "MALATANG_KO|");
    if (n < 0 || (size_t)n >= capacity) { errno = EMSGSIZE; return -1; }
    size_t used = (size_t)n;
    for (int i = 0; i < session->order.count; ++i) {
        n = snprintf(out + used, capacity - used, "%s%s",
                     i ? "," : "", session->order.ingredient[i]);
        if (n < 0 || (size_t)n >= capacity - used) {
            errno = EMSGSIZE; return -1;
        }
        used += (size_t)n;
    }
    return 0;
}

int game_manager_timed_out(const MalatangSession *session, struct timespec now)
{
    return session->running && reached(now, session->deadline);
}
int game_manager_tie_elapsed(const MalatangSession *session, struct timespec now)
{
    return session->running && session->has_winner &&
           reached(now, plus_ms(session->first_finish, TIE_WINDOW_MS));
}

IngredientStatus game_manager_submit(MalatangSession *session, int slot, const char *ingredient)
{
    if (!session || !session->running || slot < 0 || slot >= MAX_CLIENTS ||
        !ingredient || session->finished[slot])
        return INGREDIENT_INVALID;
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0 ||
        game_manager_timed_out(session, now) ||
        game_manager_tie_elapsed(session, now))
        return INGREDIENT_INVALID;
    IngredientStatus result = malatang_submit(&session->order,
                                              &session->progress[slot], ingredient);
    if (result == INGREDIENT_COMPLETE) {
        session->finished[slot] = 1;
        if (!session->has_winner) {
            session->has_winner = 1;
            session->first_finish = now;
        }
    }
    return result;
}
