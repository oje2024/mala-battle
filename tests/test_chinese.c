
#include "../game/game.h"

#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ======================================
// 1. 정답 검증용 재료 목록
// ======================================

typedef struct {
    const char *chinese;
    const char *korean;
} KnownPair;

static const KnownPair KNOWN[] = {
    {"土豆", "감자"},
    {"豆腐", "두부"},
    {"香菇", "표고버섯"},
    {"白菜", "배추"},
    {"牛肉", "소고기"},
    {"羊肉", "양고기"},
    {"虾", "새우"},
    {"莲藕", "연근"},
    {"豆芽", "숙주"},
    {"鹌鹑蛋", "메추리알"},
    {"金针菇", "팽이버섯"},
    {"木耳", "목이버섯"},
    {"粉条", "당면"},
    {"青江菜", "청경채"}
};

static const char *correct_korean(
    const char *chinese
) {
    for (
        size_t i = 0;
        i < sizeof(KNOWN) / sizeof(KNOWN[0]);
        ++i
    ) {
        if (strcmp(
                KNOWN[i].chinese,
                chinese
            ) == 0) {
            return KNOWN[i].korean;
        }
    }

    return NULL;
}

// ======================================
// 2. 문제 생성 자동 테스트
// ======================================

static void test_generated_puzzles(void) {
    for (int trial = 0; trial < 200; ++trial) {
        ChinesePuzzle p;

        assert(chinese_generate(&p) == 0);

        assert(
            p.question_count ==
            CHINESE_QUESTION_COUNT
        );

        // 후보가 모두 다른지 검사
        for (
            int i = 0;
            i < CHINESE_CANDIDATE_COUNT;
            ++i
        ) {
            assert(p.candidates[i][0] != '\0');

            for (
                int j = i + 1;
                j < CHINESE_CANDIDATE_COUNT;
                ++j
            ) {
                assert(strcmp(
                    p.candidates[i],
                    p.candidates[j]
                ) != 0);
            }
        }

        int correct[CHINESE_QUESTION_COUNT];
        int wrong[CHINESE_QUESTION_COUNT];

        for (
            int q = 0;
            q < CHINESE_QUESTION_COUNT;
            ++q
        ) {
            int answer = p.answer_index[q];

            assert(answer >= 0);
            assert(answer < CHINESE_CANDIDATE_COUNT);

            const char *korean =
                correct_korean(p.chinese_words[q]);

            assert(korean != NULL);

            assert(strcmp(
                p.candidates[answer],
                korean
            ) == 0);

            // 문제 중복 검사
            for (
                int k = q + 1;
                k < CHINESE_QUESTION_COUNT;
                ++k
            ) {
                assert(strcmp(
                    p.chinese_words[q],
                    p.chinese_words[k]
                ) != 0);
            }

            correct[q] = answer;

            wrong[q] =
                (answer + 1) %
                CHINESE_CANDIDATE_COUNT;
        }

        // 모두 정답
        assert(chinese_count_correct(
            &p,
            correct,
            CHINESE_QUESTION_COUNT
        ) == CHINESE_QUESTION_COUNT);

        // 모두 오답
        assert(chinese_count_correct(
            &p,
            wrong,
            CHINESE_QUESTION_COUNT
        ) == 0);

        // 1개만 정답
        wrong[0] = correct[0];

        assert(chinese_count_correct(
            &p,
            wrong,
            CHINESE_QUESTION_COUNT
        ) == 1);
    }
}

// ======================================
// 3. 잘못된 입력 테스트
// ======================================

static void test_invalid_inputs(void) {
    ChinesePuzzle p;

    assert(chinese_generate(NULL) == -1);
    assert(chinese_generate(&p) == 0);

    int chosen[CHINESE_QUESTION_COUNT];

    for (
        int i = 0;
        i < CHINESE_QUESTION_COUNT;
        ++i
    ) {
        chosen[i] = p.answer_index[i];
    }

    assert(chinese_count_correct(
        NULL, chosen, CHINESE_QUESTION_COUNT
    ) == -1);

    assert(chinese_count_correct(
        &p, NULL, CHINESE_QUESTION_COUNT
    ) == -1);

    assert(chinese_count_correct(
        &p, chosen, CHINESE_QUESTION_COUNT - 1
    ) == -1);

    chosen[0] = CHINESE_CANDIDATE_COUNT;

    assert(chinese_count_correct(
        &p, chosen, CHINESE_QUESTION_COUNT
    ) == -1);

    chosen[0] = p.answer_index[0];
    p.answer_index[1] = -1;

    assert(chinese_count_correct(
        &p, chosen, CHINESE_QUESTION_COUNT
    ) == -1);
}

static void run_tests(void) {
    test_generated_puzzles();
    test_invalid_inputs();

    puts("PASS: Chinese customer game logic");
}

// ======================================
// 4. 입력 문자열 파싱
// ======================================

// 화면 번호 1~4를 내부 인덱스 0~3으로 변환

static int parse_answers(
    const char *line,
    int answers[CHINESE_QUESTION_COUNT]
) {
    const char *cursor = line;

    for (
        int i = 0;
        i < CHINESE_QUESTION_COUNT;
        ++i
    ) {
        while (isspace((unsigned char)*cursor)) {
            ++cursor;
        }

        if (*cursor == '\0') {
            return -1;
        }

        errno = 0;

        char *end;
        long number = strtol(cursor, &end, 10);

        if (errno == ERANGE ||
            end == cursor ||
            number < 1 ||
            number > CHINESE_CANDIDATE_COUNT ||
            (*end != '\0' &&
             !isspace((unsigned char)*end))) {

            return -1;
        }

        answers[i] = (int)number - 1;
        cursor = end;
    }

    while (isspace((unsigned char)*cursor)) {
        ++cursor;
    }

    return *cursor == '\0' ? 0 : -1;
}

// ======================================
// 5. 직접 플레이 모드
// ======================================

static void play(void) {
    ChinesePuzzle puzzle;

    if (chinese_generate(&puzzle) < 0) {
        perror("문제 생성 실패");
        return;
    }

    puts("\n=== 중국인 손님 게임 (직접 플레이) ===");

    puts("다음 한자 재료에 해당하는");
    puts("한국어 후보 번호를 고르세요.\n");

    // 한자 문제 출력
    for (
        int q = 0;
        q < puzzle.question_count;
        ++q
    ) {
        printf(
            "문제 %d: %s\n",
            q + 1,
            puzzle.chinese_words[q]
        );
    }

    puts("\n[공통 정답 후보]");

    // 한국어 후보 출력
    for (
        int c = 0;
        c < CHINESE_CANDIDATE_COUNT;
        ++c
    ) {
        printf(
            "%d) %s\n",
            c + 1,
            puzzle.candidates[c]
        );
    }

    puts("\n입력 예시: 2 4 1");
    puts("각 문제의 후보 번호를 순서대로 입력하세요.");
    puts("단독 테스트이므로 5초 제한 시간은 적용하지 않습니다.");

    char input[128];
    int answers[CHINESE_QUESTION_COUNT];

    while (1) {
        printf("정답 입력> ");
        fflush(stdout);

        if (fgets(
                input,
                sizeof(input),
                stdin
            ) == NULL) {
            puts("\n입력이 종료되었습니다.");
            return;
        }

        // 너무 긴 입력 방지
        if (strchr(input, '\n') == NULL &&
            !feof(stdin)) {

            int c;

            while (
                (c = getchar()) != '\n' &&
                c != EOF
            ) {
            }

            puts("입력이 너무 깁니다.");
            continue;
        }

        if (parse_answers(input, answers) == 0) {
            break;
        }

        printf(
            "1~%d 사이의 번호 %d개를 입력하세요.\n",
            CHINESE_CANDIDATE_COUNT,
            CHINESE_QUESTION_COUNT
        );
    }

    // 정답 개수 검사
    int count = chinese_count_correct(
        &puzzle,
        answers,
        CHINESE_QUESTION_COUNT
    );

    if (count < 0) {
        puts("정답 판정 오류");
        return;
    }

    printf(
        "\n결과: %d / %d개 정답\n",
        count,
        puzzle.question_count
    );

    // 게임 종료 후 정답 공개
    for (
        int q = 0;
        q < puzzle.question_count;
        ++q
    ) {
        int key = puzzle.answer_index[q];

        printf(
            "문제 %d (%s): %s (정답 %d번, %s)\n",
            q + 1,
            puzzle.chinese_words[q],
            answers[q] == key ? "정답" : "오답",
            key + 1,
            puzzle.candidates[key]
        );
    }

    puts("\n※ 다른 플레이어와의 점수 비교는 서버에서 처리합니다.");
}

// ======================================
// 6. 실행 모드 선택
// ======================================

int main(int argc, char **argv) {
    if (argc == 1) {
        run_tests();
        return 0;
    }

    if (
        argc == 2 &&
        strcmp(argv[1], "--play") == 0
    ) {
        play();
        return 0;
    }

    fprintf(
        stderr,
        "사용법: %s [--play]\n",
        argv[0]
    );

    return 1;
}
