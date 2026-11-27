
#include "game.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/random.h>

// ======================================
// 1. Linux 난수 생성
// ======================================

// 0부터 limit-1까지의 난수를 생성
static int random_below(
    uint32_t limit,
    uint32_t *result
) {
    if (limit == 0 || result == NULL) {
        errno = EINVAL;
        return -1;
    }

    uint32_t value;

    // 난수 분포의 편향을 방지
    const uint32_t threshold =
        (uint32_t)(-limit) % limit;

    do {
        unsigned char *cursor =
            (unsigned char *)&value;

        size_t remaining = sizeof(value);

        while (remaining > 0) {
            ssize_t n = getrandom(
                cursor,
                remaining,
                0
            );

            if (n < 0 && errno == EINTR) {
                continue;
            }

            if (n <= 0) {
                return -1;
            }

            cursor += n;
            remaining -= (size_t)n;
        }

    } while (value < threshold);

    *result = value % limit;

    return 0;
}

// ======================================
// 2. 꿔바로우 문제 생성
// ======================================

int guobaorou_generate(
    GuobaorouPuzzle *puzzle
) {
    if (puzzle == NULL) {
        errno = EINVAL;
        return -1;
    }

    GuobaorouPuzzle generated = {0};

    // 1~9번 칸 초기화
    for (int i = 0; i < GUOBAOROU_CELL_COUNT; ++i) {
        generated.sequence[i] = i + 1;
    }

    // Fisher-Yates Shuffle
    // 각 번호를 중복 없이 무작위로 섞음
    for (
        int i = GUOBAOROU_CELL_COUNT - 1;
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

        int temp = generated.sequence[i];

        generated.sequence[i] =
            generated.sequence[j];

        generated.sequence[j] = temp;
    }

    *puzzle = generated;

    return 0;
}

// ======================================
// 3. 정답 검사
// ======================================

// 반환값
//  1 : 정답
//  0 : 오답
// -1 : 잘못된 인자 또는 문제 데이터

int guobaorou_check(
    const GuobaorouPuzzle *puzzle,
    const char *nine_digits
) {
    if (puzzle == NULL || nine_digits == NULL) {
        errno = EINVAL;
        return -1;
    }

    // 문제에 1~9가 정확히 한 번씩
    // 포함되어 있는지 검증
    int seen[GUOBAOROU_CELL_COUNT + 1] = {0};

    for (int i = 0; i < GUOBAOROU_CELL_COUNT; ++i) {
        int n = puzzle->sequence[i];

        if (
            n < 1 ||
            n > GUOBAOROU_CELL_COUNT ||
            seen[n]
        ) {
            errno = EINVAL;
            return -1;
        }

        seen[n] = 1;
    }

    // 정확히 9자리인지 검사
    if (strlen(nine_digits) != GUOBAOROU_CELL_COUNT) {
        return 0;
    }

    // 정답 순서와 한 자리씩 비교
    for (int i = 0; i < GUOBAOROU_CELL_COUNT; ++i) {
        if (
            nine_digits[i] !=
            (char)('0' + puzzle->sequence[i])
        ) {
            return 0;
        }
    }

    return 1;
}
