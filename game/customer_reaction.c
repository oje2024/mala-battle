
#include "customer_reaction.h"

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/random.h>

// ======================================
// 1. 손님 반응 대사 설정
// ======================================

#define REACTION_COUNT 5
#define GAME_COUNT 4
#define RESULT_COUNT 2

// [게임 종류][성공/실패][대사 번호]
static const char *const REACTIONS
    [GAME_COUNT][RESULT_COUNT][REACTION_COUNT] = {

    // 1. 마라탕
    {
        // 성공
        {
            "와! 주문한 재료가 전부 들어갔네요!",
            "완벽해요! 정말 맛있겠어요!",
            "제가 원하던 마라탕이에요! 감사합니다!",
            "죽기전에도 기억될 맛이에요! 황홀한 맛입니다.",
            "이곳이 앞으로 저의 최애 마라탕집이 될거에요!"
        },

        // 실패
        {
            "어? 주문한 재료가 빠진 것 같은데요?",
            "제가 주문한 마라탕이 아닌 것 같아요.",
            "아쉽네요. 다음에는 제대로 만들어 주세요!",
            "죽기전에도 기억될 맛이에요(negative). 앞으로 이런식으로 요리하실거면 장사 접으세요.",
            "이걸 먹으라고 지금 내놓으신건가요? 정말 실망이에요."
        }
    },

    // 2. 꿔바로우
    {
        // 성공
        {
            "와! 꿔바로우가 바삭하게 잘 익었네요!",
            "황금빛 꿔바로우 완성이네요!",
            "정말 맛있겠어요! 잘 먹겠습니다!",
            "마라탕과 먹으면 아주 환상적인 조합일 것 같군요!",
            "겉바속촉의 정석! 겉은 바삭한 튀김옷에 속은 육즙 가득한 고기! 정말 맛있어요!"
        },

        // 실패
        {
            "앗! 꿔바로우가 조금 탔어요!",
            "조리 순서가 잘못된 것 같은데요?",
            "조금 더 신경 써서 만들어 주세요!",
            "이걸 먹으라고 만들어주신건가요? 석탄덩어리자나요!",
            "꿔바로우가 원래 육회처럼 날고기를 먹는 음식인가요? 정말 새롭군요.."
        }
    },

    // 3. 중국인 손님
    {
        // 성공
        {
            "谢谢！주문을 정확하게 알아들으셨네요!",
            "太好了！제가 원하던 재료예요!",
            "중국어 주문도 잘 받으시네요!",
            "美味！미미~ 정말 맛있어요! 다음에 또 올게요!",
            "好吃！하오츠~ 너무 맛있어요! 사장님 최고!"
        },

        // 실패
        {
            "不是这个！제가 주문한 게 아니에요!",
            "제 말을 잘못 알아들으신 것 같아요.",
            "아쉬워요! 주문을 다시 확인해 주세요.",
            "哎哟！아이요~ 이건 제가 기대한 맛이 아닌데요?",
            "不行！부싱! 사장님, 이대로는 단골 못 하겠어요!"
            
        }
    },

    // 4. 컴플레인
    {
        // 성공
        {
            "친절하게 해결해 주셔서 감사합니다!",
            "덕분에 기분이 풀렸어요!",
            "적절하게 대응해 주셔서 감사해요!",
            "당신의 서비스 정신을 높이 평가합니다.",
            "다음에 또 올게요! 감사합니다"
    
        },

        // 실패
        {
            "이런 대응은 조금 실망스러워요.",
            "문제가 해결되지 않은 것 같은데요?",
            "다음에는 더 친절하게 대응해 주세요.",
            "다시는 이곳에 오고싶지 않군요.",
            "서비스가 정말 형편없어요. 리뷰를 통해 전세계 사람들이 이런 끔찍한 상황에 대해 알아야해요."
        }
    }
};

// ======================================
// 2. Linux getrandom() 이용
// ======================================

static int random_reaction_index(void) {

    uint32_t value = 0;

    unsigned char *bytes =
        (unsigned char *)&value;

    const uint32_t limit = REACTION_COUNT;
    const uint32_t threshold =
        (uint32_t)(-limit) % limit;

    // 나머지 연산의 편향을 줄이기 위해 재추출
    do {
        size_t received = 0;

        while (received < sizeof(value)) {

            ssize_t n = getrandom(
                bytes + received,
                sizeof(value) - received,
                0
            );

            if (n < 0 && errno == EINTR) {
                continue;
            }

            // 난수 생성 실패 시 첫 번째 대사 사용
            if (n <= 0) {
                return 0;
            }

            received += (size_t)n;
        }

    } while (value < threshold);

    return (int)(value % limit);
}

// ======================================
// 3. 손님 반응 반환
// ======================================

const char *customer_reaction_get(
    CustomerReactionGame game,
    CustomerReactionResult result
) {

    // 잘못된 게임 또는 결과값 검사
    if (game < REACTION_MALATANG ||
        game > REACTION_COMPLAINT ||
        result < REACTION_SUCCESS ||
        result > REACTION_FAILURE) {

        return NULL;
    }

    // 무작위 대사 선택
    int index = random_reaction_index();

    return REACTIONS[game][result][index];
}
