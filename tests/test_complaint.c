
#include "../game/game.h"

#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

// ======================================
// 1. 컴플레인 정답 검증용 데이터
// ======================================

typedef struct {
    const char *situation_keyword;
    const char *correct_answer_keyword;
} ExpectedCase;

static const ExpectedCase EXPECTED[] = {
    {"분모자 추가했는데", "주문 내역을 확인하고"},
    {"너무 매워서", "맵기 단계를 확인하고"},
    {"내 거부터 만들어", "형평성을 위해"},
    {"전액 환불해 주세요", "환불 가능 여부는"},
    {"일도 제대로 못 하면서", "폭언은 삼가"}
};

// ======================================
// 2. 자동 테스트
// ======================================

static void test_generated_complaints(void) {
    for (int t = 0; t < 200; ++t) {
        ComplaintPuzzle puzzle;

        assert(complaint_generate(&puzzle) == 0);

        assert(puzzle.situation[0] != '\0');
        assert(puzzle.correct_option >= 0);
        assert(puzzle.correct_option < COMPLAINT_CHOICE_COUNT);

        // 상황에 맞는 정답 대사인지 확인
        int found = 0;

        for (size_t i = 0;
             i < sizeof(EXPECTED) / sizeof(EXPECTED[0]);
             ++i) {

            if (strstr(
                    puzzle.situation,
                    EXPECTED[i].situation_keyword
                )) {

                ++found;

                assert(strstr(
                    puzzle.options[puzzle.correct_option],
                    EXPECTED[i].correct_answer_keyword
                ) != NULL);
            }
        }

        assert(found == 1);

        // 모든 선택지 검사
        for (int i = 0; i < COMPLAINT_CHOICE_COUNT; ++i) {
            assert(puzzle.options[i][0] != '\0');

            // 정답과 오답 판정 검사
            assert(complaint_is_correct(&puzzle, i) ==
                   (i == puzzle.correct_option ? 1 : 0));

            // 선택지가 중복되지 않는지 검사
            for (int j = i + 1;
                 j < COMPLAINT_CHOICE_COUNT; ++j) {

                assert(strcmp(
                    puzzle.options[i],
                    puzzle.options[j]
                ) != 0);
            }
        }
    }
}

// ======================================
// 3. 잘못된 입력 테스트
// ======================================

static void test_invalid_inputs(void) {
    ComplaintPuzzle puzzle;

    assert(complaint_generate(NULL) == -1);
    assert(complaint_generate(&puzzle) == 0);

    assert(complaint_is_correct(NULL, 0) == -1);

    assert(complaint_is_correct(
        &puzzle, -1
    ) == -1);

    assert(complaint_is_correct(
        &puzzle, COMPLAINT_CHOICE_COUNT
    ) == -1);

    ComplaintPuzzle broken = puzzle;

    broken.correct_option = -1;

    assert(complaint_is_correct(
        &broken, 0
    ) == -1);

    broken = puzzle;
    broken.options[0][0] = '\0';

    assert(complaint_is_correct(
        &broken, 0
    ) == -1);
}

static void run_auto_tests(void) {
    test_generated_complaints();
    test_invalid_inputs();

    puts("PASS: Complaint event game logic");
}

// ======================================
// 4. A/B/C 입력 처리
// ======================================

// A=0, B=1, C=2로 변환
// 잘못된 입력은 -1 반환

static int parse_choice(const char *input) {
    const unsigned char *p =
        (const unsigned char *)input;

    while (isspace(*p)) {
        ++p;
    }

    int ch = toupper(*p);

    if (ch < 'A' || ch > 'C') {
        return -1;
    }

    ++p;

    while (isspace(*p)) {
        ++p;
    }

    return *p == '\0' ? ch - 'A' : -1;
}

// ======================================
// 5. 직접 플레이 모드
// ======================================

static void run_manual_play(void) {
    ComplaintPuzzle puzzle;

    if (complaint_generate(&puzzle) < 0) {
        perror("컴플레인 문제 생성 실패");
        return;
    }

    puts("\n=== 컴플레인 이벤트 직접 플레이 ===");

    // 손님 상황 출력
    printf(
        "\n손님: \"%s\"\n\n",
        puzzle.situation
    );

    puts("[요리사의 대응 선택지]");

    // A/B/C 출력
    for (int i = 0; i < COMPLAINT_CHOICE_COUNT; ++i) {
        printf(
            "%c. \"%s\"\n",
            'A' + i,
            puzzle.options[i]
        );
    }

    puts("\nA/B/C 중 하나를 입력하고 Enter를 누르세요.");
    puts("한 번만 제출할 수 있습니다.");
    puts("(8초 제한은 서버 구현 시 적용)");

    printf("선택> ");
    fflush(stdout);

    char input[64];

    if (!fgets(input, sizeof(input), stdin)) {
        puts("\n입력이 종료되었습니다.");
        return;
    }

    // 너무 긴 입력은 거절
    if (strchr(input, '\n') == NULL && !feof(stdin)) {
        int c;

        while ((c = getchar()) != '\n' && c != EOF) {
        }

        puts("입력이 너무 깁니다. 이번 이벤트는 종료됩니다.");
        return;
    }

    int chosen = parse_choice(input);

    if (chosen < 0) {
        puts("유효하지 않은 답안입니다.");
        puts("재도전 없이 이벤트 종료.");
        return;
    }

    // 정답 여부 검사
    int result = complaint_is_correct(
        &puzzle,
        chosen
    );

    if (result < 0) {
        puts("정답 판정 오류가 발생했습니다.");
        return;
    }

    if (result == 1) {
        puts("\n정답!");
        puts("가장 먼저 제출했다면 해당 요리사 +1점");
    }
    else {
        puts("\n오답!");
        puts("가장 먼저 제출한 답안이었다면 모든 요리사 -1점");
    }

    // 테스트이므로 정답 공개
    printf(
        "\n정답은 %c번입니다.\n",
        'A' + puzzle.correct_option
    );

    printf(
        "정답 대사: \"%s\"\n",
        puzzle.options[puzzle.correct_option]
    );

    puts("\n※ 실제 점수와 가장 빠른 제출자 판정은 서버에서 처리합니다.");
}

// ======================================
// 6. 실행 모드 선택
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
