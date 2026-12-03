
#ifndef MALA_BATTLE_GAME_RULES_H
#define MALA_BATTLE_GAME_RULES_H

// =====================================
// Confirmed general rules
// =====================================

#define MIN_PLAYERS 2
#define MAX_PLAYERS 4

// Open, Middle, Close
#define TOTAL_SHIFTS 3

// 60 seconds per business shift
#define SHIFT_SECONDS 60

// =====================================
// Malatang game
// =====================================

// Minimum and maximum ingredients
#define MALATANG_MIN_INGREDIENTS 5
#define MALATANG_MAX_INGREDIENTS 13

// Same ingredient may appear twice
#define MALATANG_MAX_DUPLICATES 2

// Five ingredients: 10 seconds
#define MALATANG_BASE_SECONDS 10

// Provisional: +1 second per extra ingredient
#define MALATANG_EXTRA_SECONDS 1

// =====================================
// Guobaorou game
// =====================================

#define GUOBAOROU_CELL_COUNT 9

// Provisional: color change interval
#define GUOBAOROU_FLASH_MS 850

// Provisional: answer time in seconds
#define GUOBAOROU_ANSWER_SECONDS 10

// =====================================
// Chinese customer
// =====================================

// Confirmed: appearance probability
#define CHINESE_EVENT_PERCENT 10

// Confirmed: four answer candidates
#define CHINESE_CANDIDATE_COUNT 4

// Confirmed: answer time
#define CHINESE_ANSWER_SECONDS 7

// Provisional: number of Chinese words
#define CHINESE_QUESTION_COUNT 3

// =====================================
// Complaint event
// =====================================

// Confirmed: appearance probability
#define COMPLAINT_EVENT_PERCENT 5

// A / B / C
#define COMPLAINT_CHOICE_COUNT 3

// Provisional: answer time
#define COMPLAINT_ANSWER_SECONDS 8

// =====================================
// Scoring
// =====================================

// Correct winner
#define POINT_WIN 1

// First complaint answer is wrong:
// everyone loses one point
#define POINT_COMPLAINT_WRONG_ALL (-1)

// No progress bars or completion rates
#define SHOW_PROGRESS_PERCENT 0

// Provisional: near-simultaneous answers
#define TIE_WINDOW_MS 50

// Provisional: allow scores below zero
#define ALLOW_NEGATIVE_SCORES 1

// Provisional: English Malatang probability
#define MALATANG_ENGLISH_PERCENT 30

// =====================================
// Random game selection
// =====================================

// Provisional weights
// Malatang: 42.5%
// Guobaorou: 42.5%
// Chinese: 10%
// Complaint: 5%

#define RANDOM_WEIGHT_TOTAL 200

#define MALATANG_WEIGHT 120
#define GUOBAOROU_WEIGHT 50
#define CHINESE_WEIGHT 20
#define COMPLAINT_WEIGHT 10

// Calculate Malatang time limit
static inline int malatang_time_limit(
    int ingredient_count
) {
    if (ingredient_count < MALATANG_MIN_INGREDIENTS ||
        ingredient_count > MALATANG_MAX_INGREDIENTS) {
        return -1;
    }

    return MALATANG_BASE_SECONDS +
           (ingredient_count - MALATANG_MIN_INGREDIENTS)
           * MALATANG_EXTRA_SECONDS;
}

#endif
