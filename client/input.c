/*
키보드에서 R, S, Q를 눌렀을 때 각각 어떤 동작을 수행할지 결정하는 파일이야. 
나중에는 마라탕 재료 입력, 꿔바로우 숫자 입력 등도 여기에 추가할 거야.
*/

#include "client.h"

#include <ncursesw/ncurses.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>

void input_clear(ClientState *s)
{
    s->input_len = 0;
    s->input[0] = L'\0';
}

static void submit_answer(ClientState *s)
{
    char answer[512];

    if (s->input_len == 0)
        return;

    size_t n = wcstombs(answer, s->input,
                        sizeof(answer) - 1);

    if (n == (size_t)-1 ||
        n >= sizeof(answer) - 1) {

        snprintf(s->status, sizeof(s->status),
                 "입력 문자를 변환할 수 없습니다.");
        return;
    }

    answer[n] = '\0';

    if (s->game_type == GAME_MALATANG_KO ||
        s->game_type == GAME_MALATANG_EN) {

        if (client_send(s, MSG_INGREDIENT_SUBMIT,
                        answer) == 0)
            input_clear(s);

        return;
    }

    if (s->game_type == GAME_GUOBAOROU) {

        if (s->input_len != (size_t)s->fry_count) {
            snprintf(s->status, sizeof(s->status),
                     "%d자리 번호를 입력하세요.",
                     s->fry_count);
            return;
        }

        if (client_send(s, MSG_ANSWER, answer) == 0) {
            s->submitted = true;
            input_clear(s);
        }

        return;
    }

    if (s->game_type == GAME_CHINESE) {

        if (s->input_len != 3) {
            snprintf(s->status, sizeof(s->status),
                     "번호 3개를 입력하세요.");
            return;
        }

        char converted[16];

        snprintf(converted, sizeof(converted),
                 "%d,%d,%d",
                 answer[0] - '1',
                 answer[1] - '1',
                 answer[2] - '1');

        if (client_send(s, MSG_ANSWER,
                        converted) == 0) {
            s->submitted = true;
            input_clear(s);
        }
    }
}

void input_handle(ClientState *s,
                  wint_t key,
                  bool special)
{
    if (special && key == KEY_F(10)) {
        s->running = false;
        return;
    }

    if (s->screen != SCREEN_GAME &&
        !special && (key == L'q' || key == L'Q')) {

        s->running = false;
        return;
    }

    if (!s->connected)
        return;

    if (s->screen == SCREEN_LOBBY) {

        if (special || s->player_id <= 0)
            return;

        if (key == L'r' || key == L'R') {

            if (s->ready_pending)
                return;

            if (client_send(
                s, MSG_READY,
                s->ready ? "UNREADY" : "READY") == 0)
                s->ready_pending = true;
        }

        else if (key == L's' || key == L'S') {

            if (s->ready_pending)
                return;

            if (!s->ready) {
                snprintf(s->status, sizeof(s->status),
                         "먼저 준비 완료 상태로 바꾸세요.");
                return;
            }

            client_send(s, MSG_START_REQUEST,
                        "START");
        }

        return;
    }

    if (s->screen != SCREEN_GAME ||
        !s->active_game ||
        s->submitted)
        return;

    if (now_ms() >= s->question_deadline_ms)
        return;

    if (s->game_type == GAME_GUOBAOROU) {

        int64_t animation_end =
            s->question_start_ms
            + (int64_t)s->fry_count * s->flash_ms;

        if (now_ms() < animation_end)
            return;
    }

    if (s->game_type == GAME_COMPLAINT) {

        if (special)
            return;

        wint_t option = towupper(key);

        if (option >= L'A' && option <= L'C') {

            char answer[2] = {
                (char)('0' + option - L'A'),
                '\0'
            };

            if (client_send(s, MSG_ANSWER,
                            answer) == 0) {
                s->submitted = true;

                snprintf(s->status, sizeof(s->status),
                         "답안을 제출했습니다.");
            }
        }

        return;
    }

    if ((special && key == KEY_ENTER) ||
        (!special && (key == L'\n' ||
                      key == L'\r'))) {

        submit_answer(s);
        return;
    }

    if ((special && key == KEY_BACKSPACE) ||
        (!special && (key == 127 || key == 8))) {

        if (s->input_len > 0)
            s->input[--s->input_len] = L'\0';

        return;
    }

    if (special || !iswprint(key))
        return;

    if (s->game_type == GAME_GUOBAOROU) {

        if (key < L'1' ||
            key > (wint_t)(L'0' + s->fry_count) ||
            s->input_len >= (size_t)s->fry_count)
            return;
    }

    if (s->game_type == GAME_CHINESE) {

        if (key < L'1' || key > L'4' ||
            s->input_len >= 3)
            return;
    }

    if (s->input_len < INPUT_CAPACITY - 1) {

        s->input[s->input_len++] = (wchar_t)key;
        s->input[s->input_len] = L'\0';
    }
}
