
#include "game.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/random.h>
#include <sys/types.h>

// ======================================
// 1. 컴플레인 문제 구조체
// ======================================

typedef struct {
    const char *situation;
    const char *options[COMPLAINT_CHOICE_COUNT];
    int correct_option;
} ComplaintCase;

// ======================================
// 2. 컴플레인 상황 5개
// ======================================

// 원본 정답 위치는 문제마다 다르지만
// 게임 생성 시 A/B/C 위치를 다시 섞는다.

static const ComplaintCase CASES[] = {
    // 1. 재료 누락
    {
        "저 분모자 추가했는데 마라탕에 분모자가 없어요! 돈도 추가로 냈는데 어떻게 된 거예요?",
        {
            "분모자가 다른 재료 밑에 있을 수도 있으니 다시 한번 찾아봐 주세요.",
            "죄송합니다. 주문 내역을 확인하고, 누락된 재료를 바로 준비해 드리거나 원하시면 해당 추가 금액을 환불해 드리겠습니다.",
            "이미 조리가 끝나서 추가하기는 어렵습니다. 다음에 주문하실 때 말씀해 주세요."
        },
        1
    },

    // 2. 마라탕이 너무 매움
    {
        "저 분명히 1단계로 주문했는데 너무 매워서 못 먹겠어요! 이게 정말 1단계 맞아요?",
        {
            "불편을 드려 죄송합니다. 주문하신 맵기 단계를 확인하고, 조리 과정에 문제가 있었다면 덜 맵게 다시 준비해 드리겠습니다.",
            "1단계라도 원래 어느 정도는 매워요. 물을 조금 드셔 보시겠어요?",
            "매운 음식을 잘 못 드시는 것 같은데, 다음에는 0단계로 주문하시는 게 좋겠어요."
        },
        0
    },

    // 3. 빌런 손님 - 새치기 요구
    {
        "나 지금 급하니까 내 거부터 만들어 줘요! 다른 사람들은 좀 기다리면 되잖아요. 빨리해요!",
        {
            "급하시니까 이번 한 번만 먼저 만들어 드릴게요. 대신 다른 손님들께는 말씀하지 말아 주세요.",
            "다른 손님들도 기다리고 계신데 그렇게 말씀하시면 곤란하죠. 순서대로 기다리세요.",
            "급하신 상황은 이해합니다만, 다른 손님들과의 형평성을 위해 주문 순서대로 조리하고 있습니다. 예상 대기 시간을 안내해 드릴게요."
        },
        2
    },

    // 4. 빌런 손님 - 무리한 환불 요구
    {
        "다 먹긴 했는데 생각보다 별로였어요. 기분 나쁘니까 전액 환불해 주세요! 안 해주면 리뷰 안 좋게 쓸 거예요.",
        {
            "이미 다 드셨는데 환불을 요구하시면 어떡해요? 리뷰는 마음대로 쓰세요.",
            "만족하지 못하셨다니 죄송합니다. 어떤 점이 불편하셨는지 확인하고, 환불 가능 여부는 매장 기준에 따라 안내해 드리겠습니다.",
            "리뷰만 나쁘게 쓰지 않으시면 바로 전액 환불해 드릴게요."
        },
        1
    },

    // 5. 빌런 손님 - 직원에게 폭언
    {
        "아니, 주문한 지 얼마나 됐는데 아직도 안 나와요? 일도 제대로 못 하면서 무슨 장사를 한다는 거예요?",
        {
            "오래 기다리시게 해 죄송합니다. 주문 상태를 확인해 안내해 드리겠습니다. 다만 폭언은 삼가 주시길 부탁드립니다.",
            "저희도 바쁘게 일하고 있어요. 계속 그렇게 말씀하시면 주문을 취소해 드릴게요.",
            "정말 죄송합니다. 제가 일을 잘 못해서 그렇습니다. 어떤 말씀을 하셔도 괜찮으니 조금만 기다려 주세요."
        },
        0
    }
};

#define CASE_COUNT \
    (sizeof(CASES) / sizeof(CASES[0]))

// ======================================
// 3. Linux 난수 생성
// ======================================

static int random_u32(uint32_t *result) {
    if (result == NULL) {
        errno = EINVAL;
        return -1;
    }

    unsigned char *cursor = (unsigned char *)result;
    size_t left = sizeof(*result);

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

// 지정한 범위의 난수 생성
static int random_below(
    uint32_t limit,
    uint32_t *result
) {
    if (limit == 0 || result == NULL) {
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

    *result = value % limit;

    return 0;
}

// 문자열 복사
static int copy_text(
    char *dest,
    size_t size,
    const char *src
) {
    int n = snprintf(dest, size, "%s", src);

    if (n < 0 || (size_t)n >= size) {
        errno = EMSGSIZE;
        return -1;
    }

    return 0;
}

// ======================================
// 4. 컴플레인 문제 생성
// ======================================

int complaint_generate(ComplaintPuzzle *puzzle) {
    if (puzzle == NULL) {
        errno = EINVAL;
        return -1;
    }

    // 5개 상황 중 하나 무작위 선택
    uint32_t selected;

    if (random_below(
            (uint32_t)CASE_COUNT,
            &selected
        ) < 0) {
        return -1;
    }

    ComplaintPuzzle generated = {0};

    const ComplaintCase *source =
        &CASES[selected];

    // 손님 상황 저장
    if (copy_text(
            generated.situation,
            sizeof(generated.situation),
            source->situation
        ) < 0) {
        return -1;
    }

    // 선택지 원본 인덱스
    int order[COMPLAINT_CHOICE_COUNT];

    for (int i = 0; i < COMPLAINT_CHOICE_COUNT; ++i) {
        order[i] = i;
    }

    // Fisher-Yates Shuffle
    // A/B/C 대사 순서를 무작위로 섞는다.
    for (int i = COMPLAINT_CHOICE_COUNT - 1;
         i > 0; --i) {

        uint32_t j;

        if (random_below(
                (uint32_t)i + 1U,
                &j
            ) < 0) {
            return -1;
        }

        int temp = order[i];
        order[i] = order[j];
        order[j] = temp;
    }

    // 변경된 선택지 저장 및 정답 위치 갱신
    for (int i = 0; i < COMPLAINT_CHOICE_COUNT; ++i) {
        if (copy_text(
                generated.options[i],
                sizeof(generated.options[i]),
                source->options[order[i]]
            ) < 0) {
            return -1;
        }

        if (order[i] == source->correct_option) {
            generated.correct_option = i;
        }
    }

    *puzzle = generated;

    return 0;
}

// ======================================
// 5. 컴플레인 정답 검사
// ======================================

// 반환값:
//  1 = 정답
//  0 = 오답
// -1 = 잘못된 입력 또는 문제 데이터

int complaint_is_correct(
    const ComplaintPuzzle *puzzle,
    int chosen_index
) {
    if (puzzle == NULL ||
        puzzle->situation[0] == '\0' ||
        puzzle->correct_option < 0 ||
        puzzle->correct_option >= COMPLAINT_CHOICE_COUNT ||
        chosen_index < 0 ||
        chosen_index >= COMPLAINT_CHOICE_COUNT) {

        errno = EINVAL;
        return -1;
    }

    for (int i = 0; i < COMPLAINT_CHOICE_COUNT; ++i) {
        if (puzzle->options[i][0] == '\0') {
            errno = EINVAL;
            return -1;
        }
    }

    return chosen_index == puzzle->correct_option
        ? 1 : 0;
}
