
#ifndef CUSTOMER_REACTION_H
#define CUSTOMER_REACTION_H

// 손님 반응을 표시할 게임 종류
typedef enum {
    REACTION_MALATANG,
    REACTION_GUOBAOROU,
    REACTION_CHINESE,
    REACTION_COMPLAINT
} CustomerReactionGame;

// 게임 결과
typedef enum {
    REACTION_SUCCESS,
    REACTION_FAILURE
} CustomerReactionResult;

// 게임 종류와 결과에 맞는 손님 대사 반환
// 잘못된 인자가 전달되면 NULL 반환
const char *customer_reaction_get(
    CustomerReactionGame game,
    CustomerReactionResult result
);

#endif
