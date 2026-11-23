
#ifndef MALA_BATTLE_GAME_H
#define MALA_BATTLE_GAME_H

#include <stdint.h>

#include "../common/protocol.h"
#include "../common/game-rules.h"

#define MAX_INGREDIENT_NAME 64
#define MAX_COMPLAINT_TEXT 256
#define MAX_COMPLAINT_OPTION_TEXT 192

// =====================================
// Malatang
// =====================================

// One Malatang order
typedef struct {
    GameType type;

    // 5 to 8 ingredients
    int count;

    // Ingredient names
    // The same name may occur twice
    char ingredient[MALATANG_MAX_INGREDIENTS]
                   [MAX_INGREDIENT_NAME];

} MalatangOrder;

// Progress of one individual player
// This information stays on the server
typedef struct {
    uint8_t filled[MALATANG_MAX_INGREDIENTS];

    int filled_count;

} MalatangProgress;

// Ingredient submission results
typedef enum {
    INGREDIENT_INVALID = -1,
    INGREDIENT_EXHAUSTED = 0,
    INGREDIENT_ACCEPTED = 1,
    INGREDIENT_COMPLETE = 2

} IngredientStatus;

// Generate a new Malatang order
int malatang_generate(
    MalatangOrder *order,
    GameType type,
    int count
);

// Reset one player's progress
void malatang_progress_reset(
    MalatangProgress *progress
);

// Validate one submitted ingredient
IngredientStatus malatang_submit(
    const MalatangOrder *order,
    MalatangProgress *progress,
    const char *ingredient_name
);

// =====================================
// Guobaorou
// =====================================

// Six numbered cells
typedef struct {
    int sequence[GUOBAOROU_CELL_COUNT];

} GuobaorouPuzzle;

// Generate random sequence
int guobaorou_generate(
    GuobaorouPuzzle *puzzle
);

// Check six-digit answer
int guobaorou_check(
    const GuobaorouPuzzle *puzzle,
    const char *six_digits
);

// =====================================
// Chinese customer
// =====================================

typedef struct {
    int question_count;

    // Chinese ingredient names
    char chinese_words[CHINESE_QUESTION_COUNT]
                      [MAX_INGREDIENT_NAME];

    // Four Korean candidate answers
    char candidates[CHINESE_CANDIDATE_COUNT]
                   [MAX_INGREDIENT_NAME];

    // Correct candidate indices
    // Server-side information only
    int answer_index[CHINESE_QUESTION_COUNT];

} ChinesePuzzle;

// Generate Chinese ingredient quiz
int chinese_generate(
    ChinesePuzzle *puzzle
);

// Count correct answers
int chinese_count_correct(
    const ChinesePuzzle *puzzle,
    const int *chosen_indices,
    int count
);

// =====================================
// Complaint
// =====================================

typedef struct {
    // Customer complaint situation
    char situation[MAX_COMPLAINT_TEXT];

    // A / B / C
    char options[COMPLAINT_CHOICE_COUNT]
                [MAX_COMPLAINT_OPTION_TEXT];

    // Correct choice: 0=A, 1=B, 2=C
    int correct_option;

} ComplaintPuzzle;

// Generate complaint situation
int complaint_generate(
    ComplaintPuzzle *puzzle
);

// Check complaint answer
int complaint_is_correct(
    const ComplaintPuzzle *puzzle,
    int chosen_index
);

#endif
