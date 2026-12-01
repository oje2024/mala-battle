
#define _POSIX_C_SOURCE 200809L

#include "../game/game.h"

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

// ======================================
// 1. 무작위 문제 생성 자동 테스트
// ======================================

static void test_random_puzzles(void) {

    assert(GUOBAOROU_CELL_COUNT == 9);

    for (int trial = 0; trial < 200; ++trial) {

        GuobaorouPuzzle puzzle;

        assert(guobaorou_generate(&puzzle) == 0);

        int seen[GUOBAOROU_CELL_COUNT + 1] = {0};

        char answer[GUOBAOROU_CELL_COUNT + 1];

        for (int i = 0; i < GUOBAOROU_CELL_COUNT; ++i) {

            int n = puzzle.sequence[i];

            // 번호가 1~9 사이인지 확인
            assert(n >= 1);
            assert(n <= GUOBAOROU_CELL_COUNT);

            // 동일한 번호가 중복되지 않는지 확인
            assert(seen[n] == 0);

            seen[n] = 1;

            // 생성된 순서를 정답 문자열로 변환
            answer[i] = (char)('0' + n);
        }

        answer[GUOBAOROU_CELL_COUNT] = '\0';

        // 정답 확인
        assert(guobaorou_check(
            &puzzle, answer
        ) == 1);

        // 앞의 두 숫자를 바꿔서 오답 생성
        char temp = answer[0];
        answer[0] = answer[1];
        answer[1] = temp;

        assert(guobaorou_check(
            &puzzle, answer
        ) == 0);
    }
}

// ======================================
// 2. 정답 및 오답 처리 테스트
// ======================================

static void test_wrong_answers(void) {

    // 정답 순서: 4 → 2 → 9 → 1 → 6 → 3 → 8 → 5 → 7
    GuobaorouPuzzle puzzle = {
        {4, 2, 9, 1, 6, 3, 8, 5, 7}
    };

    // 정확한 9자리 정답
    assert(guobaorou_check(
        &puzzle, "429163857"
    ) == 1);

    // 순서 오류
    assert(guobaorou_check(
        &puzzle, "429163875"
    ) == 0);

    // 8자리만 입력
    assert(guobaorou_check(
        &puzzle, "42916385"
    ) == 0);

    // 10자리 입력
    assert(guobaorou_check(
        &puzzle, "4291638571"
    ) == 0);

    // 같은 숫자 반복
    assert(guobaorou_check(
        &puzzle, "111111111"
    ) == 0);

    // 숫자가 아닌 문자 입력
    assert(guobaorou_check(
        &puzzle, "ABCDEFGHI"
    ) == 0);

    // 일부 문자 포함
    assert(guobaorou_check(
        &puzzle, "42916385A"
    ) == 0);

    // NULL 인자 처리
    assert(guobaorou_check(
        NULL, "429163857"
    ) == -1);

    assert(guobaorou_check(
        &puzzle, NULL
    ) == -1);

    // NULL 문제 생성 검사
    assert(guobaorou_generate(NULL) == -1);

    // 중복 번호가 포함된 잘못된 문제
    GuobaorouPuzzle broken = {
        {1, 1, 2, 3, 4, 5, 6, 7, 8}
    };

    assert(guobaorou_check(
        &broken, "112345678"
    ) == -1);

    // 1~9 범위를 벗어난 잘못된 문제
    GuobaorouPuzzle out_of_range = {
        {1, 2, 3, 4, 5, 6, 7, 8, 10}
    };

    assert(guobaorou_check(
        &out_of_range, "123456781"
    ) == -1);
}

// ======================================
// 3. 자동 테스트 실행
// ======================================

static void run_auto_tests(void) {

    test_random_puzzles();
    test_wrong_answers();

    puts("PASS: Guobaorou 9-cell game logic");
}

// ======================================
// 4. 시간 지연 함수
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
// 5. 3x3 터미널 게임 화면
// ======================================

static void show_board(
    const int changed[GUOBAOROU_CELL_COUNT]
) {

    // 이전 터미널 화면 지우기
    printf("\033[2J\033[H");

    puts("==================================");
    puts("       꿔바로우 기억력 게임");
    puts("==================================\n");

    puts("노란색에서 갈색으로 변하는");
    puts("9개 칸의 순서를 기억하세요.\n");

    // 3행 x 3열 화면
    for (int i = 0; i < GUOBAOROU_CELL_COUNT; ++i) {

        if (changed[i]) {

            // 갈색 배경 + 흰색 글씨
            printf(
                "\033[48;5;94;97m  %d  \033[0m  ",
                i + 1
            );

        } else {

            // 노란색 배경 + 검정색 글씨
            printf(
                "\033[43;30m  %d  \033[0m  ",
                i + 1
            );
        }

        // 3칸마다 줄 바꿈
        if ((i + 1) % 3 == 0) {
            printf("\n\n");
        }
    }

    fflush(stdout);
}

// ======================================
// 6. 직접 플레이 모드
// ======================================

static void run_manual_play(void) {

    GuobaorouPuzzle puzzle;

    // 문제 생성
    if (guobaorou_generate(&puzzle) != 0) {
        perror("꿔바로우 문제 생성 실패");
        return;
    }

    int changed[GUOBAOROU_CELL_COUNT] = {0};

    // 처음에는 9칸 모두 노란색
    show_board(changed);

    wait_ms(1000);

    // 무작위 순서대로 갈색으로 변경
    for (int i = 0; i < GUOBAOROU_CELL_COUNT; ++i) {

        int cell = puzzle.sequence[i] - 1;

        changed[cell] = 1;

        show_board(changed);

        wait_ms(GUOBAOROU_FLASH_MS);
    }

    // 색상 변화가 끝나면 문제 화면 숨기기
    printf("\033[2J\033[H");

    puts("==================================");
    puts("          꿔바로우 정답 입력");
    puts("==================================\n");

    puts("갈색으로 변한 순서를 기억해서");
    puts("1~9번 번호를 순서대로 입력하세요.\n");

    puts("9자리 숫자를 한 번에 입력해야 합니다.");
    puts("예시: 429163857\n");

    puts("단독 테스트이므로 제한 시간은 적용되지 않습니다.\n");

    char answer[128];

    printf("정답 입력> ");
    fflush(stdout);

    if (fgets(answer, sizeof(answer), stdin) == NULL) {
        puts("\n입력이 종료되었습니다.");
        return;
    }

    // 너무 긴 입력 처리
    if (strchr(answer, '\n') == NULL &&
        !feof(stdin)) {

        int ch;

        while ((ch = getchar()) != '\n' && ch != EOF) {
        }
    }

    // 개행 문자 제거
    answer[strcspn(answer, "\r\n")] = '\0';

    // 정답 검사
    int result = guobaorou_check(
        &puzzle,
        answer
    );

    if (result == 1) {

        puts("\n==================================");
        puts(" A 플레이어가 꿔바로우를 완성했습니다!");
        puts("==================================");

    } else if (result == 0) {

        puts("\n오답입니다!");

    } else {

        puts("\n정답 검사 오류가 발생했습니다.");
    }

    // 직접 플레이 테스트이므로 정답 공개
    printf("\n실제 정답: ");

    for (int i = 0; i < GUOBAOROU_CELL_COUNT; ++i) {
        printf("%d", puzzle.sequence[i]);
    }

    printf("\n");
}

// ======================================
// 7. 실행 모드 선택
// ======================================

int main(int argc, char **argv) {

    if (argc == 1) {
        run_auto_tests();
        return 0;
    }

    if (argc == 2 &&
        strcmp(argv[1], "--play") == 0) {

        run_manual_play();
        return 0;
    }

    fprintf(
        stderr,
        "사용법: %s [--play]\n",
        argv[0]
    );

    return 1;
}
