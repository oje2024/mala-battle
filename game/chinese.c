
#include "game.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/random.h>
#include <sys/types.h>

// ======================================
// 1. 중국어 - 한국어 재료 목록
// ======================================

typedef struct {
    const char *chinese;
    const char *korean;
} IngredientPair;

static const IngredientPair INGREDIENTS[] = {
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

#define POOL_COUNT \
    (sizeof(INGREDIENTS) / sizeof(INGREDIENTS[0]))

// ======================================
// 2. Linux 난수 생성
// ======================================

static int random_u32(uint32_t *out) {
    unsigned char *cursor = (unsigned char *)out;
    size_t left = sizeof(*out);

    while (left > 0) {
        ssize_t n = getrandom(cursor, left, 0);

        if (n < 0 && errno == EINTR) {
            continue;
        }

        if (n <= 0) {
            if (n == 0) {
                errno = EIO;
            }
            return -1;
        }

        cursor += (size_t)n;
        left -= (size_t)n;
    }

    return 0;
}

// 0부터 limit-1까지 무작위 번호 생성
static int random_below(
    uint32_t limit,
    uint32_t *out
) {
    if (limit == 0 || out == NULL) {
        errno = EINVAL;
        return -1;
    }

    const uint32_t threshold =
        (uint32_t)(-limit) % limit;

    uint32_t value;

    do {
        if (random_u32(&value) < 0) {
            return -1;
        }
    } while (value < threshold);

    *out = value % limit;

    return 0;
}

// 문자열을 안전하게 복사
static int copy_name(
    char dest[MAX_INGREDIENT_NAME],
    const char *src
) {
    int length = snprintf(
        dest,
        MAX_INGREDIENT_NAME,
        "%s",
        src
    );

    if (length < 0 ||
        length >= MAX_INGREDIENT_NAME) {
        errno = EMSGSIZE;
        return -1;
    }

    return 0;
}

// ======================================
// 3. 중국인 손님 문제 생성
// ======================================

int chinese_generate(ChinesePuzzle *puzzle) {
    if (puzzle == NULL ||
        POOL_COUNT < CHINESE_CANDIDATE_COUNT ||
        CHINESE_QUESTION_COUNT >
            CHINESE_CANDIDATE_COUNT) {

        errno = EINVAL;
        return -1;
    }

    ChinesePuzzle next = {0};
    next.question_count = CHINESE_QUESTION_COUNT;

    // 재료 번호 목록
    size_t indices[POOL_COUNT];

    for (size_t i = 0; i < POOL_COUNT; ++i) {
        indices[i] = i;
    }

    // 중복 없이 4개 재료 선택
    // Partial Fisher-Yates Shuffle
    for (
        size_t i = 0;
        i < CHINESE_CANDIDATE_COUNT;
        ++i
    ) {
        uint32_t offset;

        if (random_below(
                (uint32_t)(POOL_COUNT - i),
                &offset
            ) < 0) {
            return -1;
        }

        size_t j = i + offset;

        size_t temp = indices[i];
        indices[i] = indices[j];
        indices[j] = temp;
    }

    // 처음 3개를 문제로 사용
    for (
        int q = 0;
        q < CHINESE_QUESTION_COUNT;
        ++q
    ) {
        if (copy_name(
                next.chinese_words[q],
                INGREDIENTS[indices[q]].chinese
            ) < 0) {
            return -1;
        }
    }

    // 정답 3개와 오답 후보 1개
    size_t choices[CHINESE_CANDIDATE_COUNT];

    for (
        int i = 0;
        i < CHINESE_CANDIDATE_COUNT;
        ++i
    ) {
        choices[i] = indices[i];
    }

    // 후보 순서 다시 섞기
    for (
        int i = CHINESE_CANDIDATE_COUNT - 1;
        i > 0;
        --i
    ) {
        uint32_t j;

        if (random_below(
                (uint32_t)i + 1U,
                &j
            ) < 0) {
            return -1;
        }

        size_t temp = choices[i];
        choices[i] = choices[j];
        choices[j] = temp;
    }

    // 한국어 후보 저장
    for (
        int c = 0;
        c < CHINESE_CANDIDATE_COUNT;
        ++c
    ) {
        if (copy_name(
                next.candidates[c],
                INGREDIENTS[choices[c]].korean
            ) < 0) {
            return -1;
        }
    }

    // 정답 인덱스 저장
    for (
        int q = 0;
        q < CHINESE_QUESTION_COUNT;
        ++q
    ) {
        for (
            int c = 0;
            c < CHINESE_CANDIDATE_COUNT;
            ++c
        ) {
            if (indices[q] == choices[c]) {
                next.answer_index[q] = c;
                break;
            }
        }
    }

    *puzzle = next;

    return 0;
}

// ======================================
// 4. 정답 개수 계산
// ======================================

// 반환값:
// 0~question_count: 정답 개수
// -1: 잘못된 입력 또는 문제 데이터

int chinese_count_correct(
    const ChinesePuzzle *puzzle,
    const int *chosen_indices,
    int count
) {
    if (puzzle == NULL ||
        chosen_indices == NULL ||
        puzzle->question_count !=
            CHINESE_QUESTION_COUNT ||
        count != puzzle->question_count) {

        errno = EINVAL;
        return -1;
    }

    for (
        int c = 0;
        c < CHINESE_CANDIDATE_COUNT;
        ++c
    ) {
        if (puzzle->candidates[c][0] == '\0') {
            errno = EINVAL;
            return -1;
        }
    }

    int correct = 0;

    for (int q = 0; q < count; ++q) {
        if (puzzle->chinese_words[q][0] == '\0' ||
            puzzle->answer_index[q] < 0 ||
            puzzle->answer_index[q] >=
                CHINESE_CANDIDATE_COUNT ||
            chosen_indices[q] < 0 ||
            chosen_indices[q] >=
                CHINESE_CANDIDATE_COUNT) {

            errno = EINVAL;
            return -1;
        }

        if (chosen_indices[q] ==
            puzzle->answer_index[q]) {
            ++correct;
        }
    }

    return correct;
}
