
#define _POSIX_C_SOURCE 200809L

#include "../game/game.h"

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

// ======================================
// 1. 기존 자동 테스트
// ======================================

static void test_random_puzzles(void) {
    for (int trial = 0; trial < 200; ++trial) {
        GuobaorouPuzzle puzzle;

        assert(guobaorou_generate(&puzzle) == 0);

        int seen[GUOBAOROU_CELL_COUNT + 1] = {0};

        char answer[GUOBAOROU_CELL_COUNT + 1];

        for (int i = 0; i < GUOBAOROU_CELL_COUNT; ++i) {
            int n = puzzle.sequence[i];

            assert(n >= 1 && n <= GUOBAOROU_CELL_COUNT);
            assert(seen[n] == 0);

            seen[n] = 1;
            answer[i] = (char)('0' + n);
        }

        answer[GUOBAOROU_CELL_COUNT] = '\0';

        assert(guobaorou_check(
            &puzzle, answer
        ) == 1);

        char temp = answer[0];
        answer[0] = answer[1];
        answer[1] = temp;

        assert(guobaorou_check(
            &puzzle, answer
        ) == 0);
    }
}

static void test_wrong_answers(void) {
    GuobaorouPuzzle puzzle = {
        {4, 2, 6, 1, 3, 5}
    };

    assert(guobaorou_check(
        &puzzle, "426135"
    ) == 1);

    assert(guobaorou_check(
        &puzzle, "426153"
    ) == 0);

    assert(guobaorou_check(
        &puzzle, "42613"
    ) == 0);

    assert(guobaorou_check(
        &puzzle, "111111"
    ) == 0);

    assert(guobaorou_check(
        &puzzle, "ABCDEF"
    ) == 0);

    assert(guobaorou_check(
        NULL, "426135"
    ) == -1);

    assert(guobaorou_check(
        &puzzle, NULL
    ) == -1);

    assert(guobaorou_generate(NULL) == -1);

    GuobaorouPuzzle broken = {
        {1, 1, 2, 3, 4, 5}
    };

    assert(guobaorou_check(
        &broken, "112345"
    ) == -1);
}

static void run_auto_tests(void) {
    test_random_puzzles();
    test_wrong_answers();

    puts("PASS: Guobaorou game logic");
}

// ======================================
// 2. 시간 지연 함수
// ======================================

static void wait_ms(long ms) {
    struct timespec remaining = {
        ms / 1000,
        (ms % 1000) * 1000000L
    };

    while (nanosleep(
        &remaining,
        &remaining
    ) == -1 && errno == EINTR) {
    }
}

// ======================================
// 3. 터미널 색상 표시
// ======================================

static void show_board(
    const int changed[GUOBAOROU_CELL_COUNT]
) {
    // 터미널 화면 지우기
    printf("\033[2J\033[H");

    puts("=== 꿔바로우 순서 기억 게임 ===\n");
    puts("노란색에서 갈색으로 변하는 순서를 기억하세요.\n");

    for (int i = 0; i < GUOBAOROU_CELL_COUNT; ++i) {

        if (changed[i]) {
            // 갈색 배경
            printf(
                "\033[48;5;94;97m %d \033[0m ",
                i + 1
            );
        }
        else {
            // 노란색 배경
            printf(
                "\033[43;30m %d \033[0m ",
                i + 1
            );
        }
    }

    printf("\n");
    fflush(stdout);
}

// ======================================
// 4. 직접 플레이 모드
// ======================================

static void run_manual_play(void) {
    GuobaorouPuzzle puzzle;

    if (guobaorou_generate(&puzzle) != 0) {
        perror("문제 생성 실패");
        return;
    }

    int changed[GUOBAOROU_CELL_COUNT] = {0};

    // 모든 칸 노란색
    show_board(changed);
    wait_ms(1000);

    // 무작위 순서대로 갈색 변경
    for (int i = 0; i < GUOBAOROU_CELL_COUNT; ++i) {

        int cell = puzzle.sequence[i] - 1;

        changed[cell] = 1;

        show_board(changed);

        wait_ms(GUOBAOROU_FLASH_MS);
    }

    // 문제 화면 숨기기
    printf("\033[2J\033[H");

    puts("=== 꿔바로우 정답 입력 ===");
    puts("갈색으로 변한 순서를 입력하세요.");
    puts("번호 6개를 한 번에 입력해야 합니다.");
    puts("예시: 426135");
    puts("이 테스트에는 제한 시간이 적용되지 않습니다.\n");

    char answer[128];

    printf("정답 입력> ");
    fflush(stdout);

    if (fgets(answer, sizeof(answer), stdin) == NULL) {
        return;
    }

    answer[strcspn(answer, "\r\n")] = '\0';

    int result = guobaorou_check(
        &puzzle,
        answer
    );

    if (result == 1) {
        puts("\nA 플레이어가 꿔바로우를 완성했습니다!");
    }
    else if (result == 0) {
        puts("\n오답입니다.");
    }
    else {
        puts("\n정답 검사 오류가 발생했습니다.");
    }

    // 테스트를 위해 정답 공개
    printf("실제 정답: ");

    for (int i = 0; i < GUOBAOROU_CELL_COUNT; ++i) {
        printf("%d", puzzle.sequence[i]);
    }

    printf("\n");
}

// ======================================
// 5. 실행 모드 선택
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
