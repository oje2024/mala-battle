
#include "game.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/random.h>

// ======================================
// 1. 마라탕 재료 목록
// ======================================

// 한국어 재료 목록
static const char *const INGREDIENTS_KO[] = {
    "청경채",
    "푸주",
    "분모자",
    "소고기",
    "양고기",
    "숙주",
    "배추",
    "팽이버섯",
    "목이버섯",
    "연근",
    "감자",
    "두부",
    "메추리알",
    "새우",
    "죽순",
    "중국당면",
    "날치알완자",
    "치즈떡",
    "고구마떡",
    "옥수수면",
    "뉴진면",
    "고수",
    "유부",
    "소세지"
};

// 영어 재료 목록
// 한국어 목록과 인덱스가 대응됨
static const char *const INGREDIENTS_EN[] = {
    "bok choy",
    "tofu skin",
    "wide glass noodles",
    "beef",
    "lamb",
    "bean sprouts",
    "napa cabbage",
    "enoki mushroom",
    "wood ear mushroom",
    "lotus root",
    "potato",
    "tofu",
    "quail eggs",
    "shrimp",
    "bamboo shoots",
    "bunmoja noodles",
    "flying fish roe balls",
    "cheese rice cake",
    "sweet potato rice cake",
    "corn noodles",
    "New Jin noodles",
    "coriander",
    "fried tofu",
    "sausage"
};

#define INGREDIENT_POOL_COUNT \
    (sizeof(INGREDIENTS_KO) / sizeof(INGREDIENTS_KO[0]))

// ======================================
// 2. Linux 난수 생성
// ======================================

// getrandom()을 이용해 32비트 난수 생성
static int random_u32(uint32_t *out) {
    if (out == NULL) {
        errno = EINVAL;
        return -1;
    }

    unsigned char *bytes = (unsigned char *)out;
    size_t used = 0;

    while (used < sizeof(*out)) {
        ssize_t n = getrandom(
            bytes + used,
            sizeof(*out) - used,
            0
        );

        if (n < 0 && errno == EINTR) {
            continue;
        }

        if (n <= 0) {
            return -1;
        }

        used += (size_t)n;
    }

    return 0;
}

// 0부터 limit-1까지 난수 생성
static int random_index(
    uint32_t limit,
    uint32_t *out
) {
    if (limit == 0 || out == NULL) {
        errno = EINVAL;
        return -1;
    }

    // 나머지 연산의 편향을 줄이기 위한 처리
    const uint32_t threshold =
        (uint32_t)(-limit) % limit;

    uint32_t value = 0;

    do {
        if (random_u32(&value) < 0) {
            return -1;
        }
    } while (value < threshold);

    *out = value % limit;

    return 0;
}

// ======================================
// 3. 마라탕 주문 생성
// ======================================

int malatang_generate(
    MalatangOrder *order,
    GameType type,
    int count
) {
    // 입력값 검사
    if (order == NULL ||
        (type != GAME_MALATANG_KO &&
         type != GAME_MALATANG_EN) ||
        count < MALATANG_MIN_INGREDIENTS ||
        count > MALATANG_MAX_INGREDIENTS) {

        errno = EINVAL;
        return -1;
    }

    MalatangOrder generated = {0};

    generated.type = type;
    generated.count = count;

    // 각 재료가 선택된 횟수
    unsigned char chosen_count[INGREDIENT_POOL_COUNT] = {0};

    const char *const *names =
        (type == GAME_MALATANG_KO)
        ? INGREDIENTS_KO
        : INGREDIENTS_EN;

    for (int slot = 0; slot < count; ++slot) {

        // 아직 두 번 미만 선택된 재료 목록
        size_t eligible[INGREDIENT_POOL_COUNT];
        size_t eligible_count = 0;

        for (size_t j = 0; j < INGREDIENT_POOL_COUNT; ++j) {
            if (chosen_count[j] < MALATANG_MAX_DUPLICATES) {
                eligible[eligible_count++] = j;
            }
        }

        if (eligible_count == 0) {
            errno = ERANGE;
            return -1;
        }

        // 사용 가능한 재료 중 하나 선택
        uint32_t pick = 0;

        if (random_index(
                (uint32_t)eligible_count,
                &pick
            ) < 0) {
            return -1;
        }

        const size_t index = eligible[pick];

        // 재료 선택 횟수 증가
        ++chosen_count[index];

        // 주문에 재료 이름 저장
        int n = snprintf(
            generated.ingredient[slot],
            MAX_INGREDIENT_NAME,
            "%s",
            names[index]
        );

        if (n < 0 || n >= MAX_INGREDIENT_NAME) {
            errno = EMSGSIZE;
            return -1;
        }
    }

    *order = generated;

    return 0;
}

// ======================================
// 4. 플레이어 진행 상태 초기화
// ======================================

void malatang_progress_reset(
    MalatangProgress *progress
) {
    if (progress != NULL) {
        memset(progress, 0, sizeof(*progress));
    }
}

// ======================================
// 5. 재료 제출 및 정답 판정
// ======================================

IngredientStatus malatang_submit(
    const MalatangOrder *order,
    MalatangProgress *progress,
    const char *ingredient_name
) {
    // 잘못된 입력값 검사
    if (order == NULL ||
        progress == NULL ||
        ingredient_name == NULL ||
        order->count < MALATANG_MIN_INGREDIENTS ||
        order->count > MALATANG_MAX_INGREDIENTS ||
        progress->filled_count < 0 ||
        progress->filled_count > order->count ||
        ingredient_name[0] == '\0') {

        return INGREDIENT_INVALID;
    }

    int appeared = 0;

    // 주문된 재료 목록 확인
    for (int i = 0; i < order->count; ++i) {

        if (strcmp(
                order->ingredient[i],
                ingredient_name
            ) != 0) {
            continue;
        }

        appeared = 1;

        // 아직 입력하지 않은 재료라면 인정
        if (!progress->filled[i]) {

            progress->filled[i] = 1;
            ++progress->filled_count;

            // 모든 재료 입력 완료
            if (progress->filled_count == order->count) {
                return INGREDIENT_COMPLETE;
            }

            return INGREDIENT_ACCEPTED;
        }
    }

    // 주문에 있지만 필요한 개수만큼 이미 입력함
    if (appeared) {
        return INGREDIENT_EXHAUSTED;
    }

    // 주문에 없는 재료
    return INGREDIENT_INVALID;
}
