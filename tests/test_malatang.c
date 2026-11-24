
#include "../game/game.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ======================================
// 1. 기존 자동 테스트
// ======================================

static void test_generated_orders(void) {
    for (int trial = 0; trial < 200; ++trial) {
        MalatangOrder order;

        int count = MALATANG_MIN_INGREDIENTS +
            trial % (MALATANG_MAX_INGREDIENTS -
                     MALATANG_MIN_INGREDIENTS + 1);

        GameType type = trial % 2
            ? GAME_MALATANG_EN
            : GAME_MALATANG_KO;

        assert(malatang_generate(
            &order, type, count
        ) == 0);

        assert(order.type == type);
        assert(order.count == count);

        for (int i = 0; i < count; ++i) {
            int copies = 0;

            assert(order.ingredient[i][0] != '\0');

            for (int j = 0; j < count; ++j) {
                if (strcmp(order.ingredient[i],
                           order.ingredient[j]) == 0) {
                    ++copies;
                }
            }

            assert(copies <= MALATANG_MAX_DUPLICATES);
        }
    }
}

static void test_player_progress(void) {
    MalatangOrder order = {0};

    order.type = GAME_MALATANG_KO;
    order.count = 5;

    strcpy(order.ingredient[0], "청경채");
    strcpy(order.ingredient[1], "푸주");
    strcpy(order.ingredient[2], "청경채");
    strcpy(order.ingredient[3], "소고기");
    strcpy(order.ingredient[4], "분모자");

    MalatangProgress player_a;
    MalatangProgress player_b;

    malatang_progress_reset(&player_a);
    malatang_progress_reset(&player_b);

    assert(malatang_submit(
        &order, &player_a, "청경채"
    ) == INGREDIENT_ACCEPTED);

    assert(malatang_submit(
        &order, &player_b, "청경채"
    ) == INGREDIENT_ACCEPTED);

    assert(player_a.filled_count == 1);
    assert(player_b.filled_count == 1);

    assert(malatang_submit(
        &order, &player_a, "청경채"
    ) == INGREDIENT_ACCEPTED);

    assert(malatang_submit(
        &order, &player_a, "청경채"
    ) == INGREDIENT_EXHAUSTED);

    assert(malatang_submit(
        &order, &player_a, "오답"
    ) == INGREDIENT_INVALID);

    assert(malatang_submit(
        &order, &player_a, "소고기"
    ) == INGREDIENT_ACCEPTED);

    assert(malatang_submit(
        &order, &player_a, "푸주"
    ) == INGREDIENT_ACCEPTED);

    assert(malatang_submit(
        &order, &player_a, "분모자"
    ) == INGREDIENT_COMPLETE);

    assert(player_a.filled_count == 5);
    assert(player_b.filled_count == 1);
}

static void run_auto_tests(void) {
    test_generated_orders();
    test_player_progress();

    puts("PASS: Malatang game logic");
}

// ======================================
// 2. 터미널 입력 함수
// ======================================

static int read_line(
    char *buffer,
    size_t capacity
) {
    if (fgets(buffer, (int)capacity, stdin) == NULL) {
        return 0;
    }

    size_t len = strcspn(buffer, "\n");

    if (buffer[len] == '\n') {
        buffer[len] = '\0';
    } else {
        int c;

        while ((c = getchar()) != '\n' && c != EOF) {
        }
    }

    len = strlen(buffer);

    if (len > 0 && buffer[len - 1] == '\r') {
        buffer[len - 1] = '\0';
    }

    return 1;
}

// ======================================
// 3. 직접 플레이 모드
// ======================================

static void run_manual_play(void) {
    char input[128];

    puts("\n=== 마라탕 직접 플레이 테스트 ===");

    printf("언어 선택 1=한국어, 2=영어 (Enter=1): ");
    fflush(stdout);

    if (!read_line(input, sizeof(input))) {
        return;
    }

    GameType type = strcmp(input, "2") == 0
        ? GAME_MALATANG_EN
        : GAME_MALATANG_KO;

    printf("재료 개수 5~13 (Enter=5): ");
    fflush(stdout);

    if (!read_line(input, sizeof(input))) {
        return;
    }

    int count = MALATANG_MIN_INGREDIENTS;

    if (input[0] != '\0') {
        char *end;

        long parsed = strtol(input, &end, 10);

        if (*end != '\0' ||
            parsed < MALATANG_MIN_INGREDIENTS ||
            parsed > MALATANG_MAX_INGREDIENTS) {

            puts("잘못된 재료 개수입니다.");
            return;
        }

        count = (int)parsed;
    }

    // 주문 생성
    MalatangOrder order;
    MalatangProgress progress;

    if (malatang_generate(&order, type, count) != 0) {
        perror("주문 생성 실패");
        return;
    }

    malatang_progress_reset(&progress);

    // 주문 표시
    printf("\n[손님 주문]\n");

    for (int i = 0; i < order.count; ++i) {
        printf("%s", order.ingredient[i]);

        if (i + 1 < order.count) {
            printf(", ");
        }
    }

    printf("\n\n");
    puts("재료를 하나씩 입력하고 Enter를 누르세요.");
    puts("같은 재료가 두 번 나오면 두 번 입력해야 합니다.");
    puts("종료하려면 q를 입력하세요.");
    puts("이 테스트에는 제한 시간이 적용되지 않습니다.\n");

    // 재료 하나씩 입력
    while (1) {
        printf("재료 입력> ");
        fflush(stdout);

        if (!read_line(input, sizeof(input))) {
            puts("\n입력이 종료되었습니다.");
            break;
        }

        if (strcmp(input, "q") == 0) {
            puts("테스트를 종료합니다.");
            break;
        }

        IngredientStatus status = malatang_submit(
            &order,
            &progress,
            input
        );

        switch (status) {
            case INGREDIENT_ACCEPTED:
                puts("재료를 정상적으로 담았습니다.");
                break;

            case INGREDIENT_EXHAUSTED:
                puts("이미 필요한 개수만큼 담은 재료입니다.");
                break;

            case INGREDIENT_INVALID:
                puts("잘못된 재료입니다.");
                break;

            case INGREDIENT_COMPLETE:
                puts("\n================================");
                puts("A 플레이어가 마라탕을 완성했습니다!");
                puts("================================");
                return;
        }
    }
}

// ======================================
// 4. 실행 모드 선택
// ======================================

int main(int argc, char **argv) {
    if (argc == 1) {
        run_auto_tests();
    }
    else if (argc == 2 &&
             strcmp(argv[1], "--play") == 0) {
        run_manual_play();
    }
    else {
        fprintf(stderr,
                "사용법: %s [--play]\n",
                argv[0]);
        return 1;
    }

    return 0;
}
