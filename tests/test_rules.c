
#include "../common/game-rules.h"
#include "../game/game.h"

#include <assert.h>
#include <stdio.h>

int main(void) {

    // Player count
    assert(MIN_PLAYERS == 2);
    assert(MAX_PLAYERS == 4);

    // Business shifts
    assert(TOTAL_SHIFTS == 3);
    assert(SHIFT_SECONDS == 60);

    // Malatang
    assert(MALATANG_MIN_INGREDIENTS == 5);
    assert(MALATANG_MAX_INGREDIENTS == 13);
    assert(MALATANG_MAX_DUPLICATES == 2);

    assert(malatang_time_limit(5) == 10);
    assert(malatang_time_limit(8) == 13);
    assert(malatang_time_limit(9) == 14);
    assert(malatang_time_limit(14) == -1);

    // Guobaorou
    assert(GUOBAOROU_CELL_COUNT == 9);

    // Chinese customer
    assert(CHINESE_CANDIDATE_COUNT == 4);
    assert(CHINESE_ANSWER_SECONDS == 7);
    assert(CHINESE_EVENT_PERCENT == 10);

    // Complaint
    assert(COMPLAINT_EVENT_PERCENT == 5);

    // Random game weights
    assert(
        MALATANG_WEIGHT +
        GUOBAOROU_WEIGHT +
        CHINESE_WEIGHT +
        COMPLAINT_WEIGHT ==
        RANDOM_WEIGHT_TOTAL
    );

    // No progress percentage
    assert(SHOW_PROGRESS_PERCENT == 0);

    puts(
        "PASS: shared game constants and headers"
    );

    return 0;
}
