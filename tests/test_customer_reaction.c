
#include "../game/customer_reaction.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

// ======================================
// 1. 자동 테스트
// ======================================

static void run_tests(void) {

    // 게임 4개 × 결과 2개 × 100회 반복
    for (int game = REACTION_MALATANG;
         game <= REACTION_COMPLAINT;
         ++game) {

        for (int result = REACTION_SUCCESS;
             result <= REACTION_FAILURE;
             ++result) {

            for (int i = 0; i < 100; ++i) {

                const char *reaction =
                    customer_reaction_get(
                        (CustomerReactionGame)game,
                        (CustomerReactionResult)result
                    );

                assert(reaction != NULL);
                assert(strlen(reaction) > 0);
            }
        }
    }

    // 잘못된 게임 종류
    assert(customer_reaction_get(
        (CustomerReactionGame)-1,
        REACTION_SUCCESS
    ) == NULL);

    // 잘못된 결과값
    assert(customer_reaction_get(
        REACTION_MALATANG,
        (CustomerReactionResult)99
    ) == NULL);

    puts("PASS: Customer reaction tests");
}

// ======================================
// 2. 터미널 반응 출력
// ======================================

static void show_reactions(void) {

    const char *game_names[] = {
        "마라탕",
        "꿔바로우",
        "중국인 손님",
        "컴플레인"
    };

    for (int game = 0; game < 4; ++game) {

        printf("\n=== %s ===\n", game_names[game]);

        const char *success =
            customer_reaction_get(
                (CustomerReactionGame)game,
                REACTION_SUCCESS
            );

        const char *failure =
            customer_reaction_get(
                (CustomerReactionGame)game,
                REACTION_FAILURE
            );

        printf("[성공] %s\n", success);
        printf("[실패] %s\n", failure);
    }
}

// ======================================
// 3. 메인 함수
// ======================================

int main(void) {

    run_tests();
    show_reactions();

    return 0;
}
