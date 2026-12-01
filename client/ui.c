
#include "client.h"

#include <ncursesw/ncurses.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

enum {
    C_TITLE = 1,
    C_GREEN,
    C_CYAN,
    C_RED,
    C_WHITE,
    C_RAW,
    C_COOKED
};

void ui_init(void)
{
    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    timeout(30);
    curs_set(0);

    if (has_colors()) {
        start_color();
        use_default_colors();

        init_pair(C_TITLE, COLOR_YELLOW, -1);
        init_pair(C_GREEN, COLOR_GREEN, -1);
        init_pair(C_CYAN, COLOR_CYAN, -1);
        init_pair(C_RED, COLOR_RED, -1);
        init_pair(C_WHITE, COLOR_WHITE, -1);

        short yellow = COLOR_YELLOW;
        short brown = COLOR_RED;

        if (COLORS >= 256) {
            yellow = 220;
            brown = 94;
        }

        init_pair(C_RAW, COLOR_BLACK, yellow);
        init_pair(C_COOKED, COLOR_WHITE, brown);
    }
}

void ui_shutdown(void)
{
    endwin();
}

static const char *shift_name(int round)
{
    switch (round) {
    case 1: return "오픈 영업";
    case 2: return "미들 영업";
    case 3: return "마감 영업";
    default: return "대기실";
    }
}

/* UTF-8 문자를 터미널 표시 폭에 맞게 출력 */
static void put_text(int y, int x,
                     const char *str,
                     int width)
{
    if (width <= 0 || y < 0 || y >= LINES ||
        x < 0 || x >= COLS)
        return;

    if (width > COLS - x - 1)
        width = COLS - x - 1;

    wchar_t text[2048];

    size_t n = mbstowcs(text, str, 2047);

    if (n == (size_t)-1)
        return;

    text[n] = L'\0';

    move(y, x);

    int used = 0;

    for (size_t i = 0; i < n; i++) {

        int w = wcwidth(text[i]);

        if (w < 0)
            continue;

        if (used + w > width)
            break;

        addnwstr(&text[i], 1);
        used += w;
    }
}

static int display_width(const char *str)
{
    wchar_t text[2048];

    size_t n = mbstowcs(text, str, 2047);

    if (n == (size_t)-1)
        return (int)strlen(str);

    text[n] = L'\0';

    int width = wcswidth(text, n);

    return width < 0 ? (int)n : width;
}

static void center_text(int row,
                        const char *str,
                        int color)
{
    int x = (COLS - display_width(str)) / 2;

    if (x < 2)
        x = 2;

    attron(COLOR_PAIR(color) | A_BOLD);
    put_text(row, x, str, COLS - x - 2);
    attroff(COLOR_PAIR(color) | A_BOLD);
}

static void section(int row, const char *title)
{
    attron(COLOR_PAIR(C_TITLE) | A_BOLD);
    put_text(row, 4, title, COLS - 8);
    attroff(COLOR_PAIR(C_TITLE) | A_BOLD);
}

static int remaining_seconds(int64_t deadline)
{
    int64_t left = deadline - now_ms();

    if (left <= 0)
        return 0;

    return (int)((left + 999) / 1000);
}

static void draw_header(const ClientState *s)
{
    center_text(1, "M A L A   B A T T L E",
                C_TITLE);

    mvhline(3, 1, ACS_HLINE, COLS - 2);

    char top[128];

    snprintf(top, sizeof(top),
             "Player %d | %s",
             s->player_id,
             shift_name(s->round));

    put_text(4, 3, top, COLS - 25);

    if (s->screen == SCREEN_GAME) {

        int seconds = remaining_seconds(
            s->shift_start_ms + 60000);

        mvprintw(4, COLS - 19,
                 "SHIFT ~%02ds", seconds);
    }

    if (s->round > 0) {

        int x = 3;

        for (int i = 0; i < UI_MAX_PLAYERS; i++) {

            if (!s->participants[i])
                continue;

            if (i + 1 == s->player_id)
                attron(COLOR_PAIR(C_GREEN) | A_BOLD);

            mvprintw(5, x, "P%d: %d점",
                     i + 1, s->scores[i]);

            if (i + 1 == s->player_id)
                attroff(COLOR_PAIR(C_GREEN) | A_BOLD);

            x += (COLS - 6) / UI_MAX_PLAYERS;
        }
    }

    mvhline(6, 1, ACS_HLINE, COLS - 2);
}

static void draw_lobby(const ClientState *s)
{
    center_text(8, "GAME LOBBY", C_CYAN);
    center_text(10, "마라탕 가게에 오신 것을 환영합니다!",
                C_WHITE);

    char nickname[128];

    snprintf(nickname, sizeof(nickname),
             "닉네임: %s", s->nickname);

    put_text(12, 5, nickname, COLS - 10);
    mvprintw(13, 5, "Player ID: %d", s->player_id);

    attron(COLOR_PAIR(s->ready ? C_GREEN : C_TITLE)
           | A_BOLD);

    mvprintw(14, 5, "상태: %s",
             s->ready_pending ? "WAIT..."
             : s->ready ? "READY" : "WAITING");

    attroff(COLOR_PAIR(s->ready ? C_GREEN : C_TITLE)
            | A_BOLD);

    put_text(16, 5, "[R] 준비 / 준비 취소",
             COLS - 10);

    put_text(17, 5, "[S] 게임 시작   [Q] 종료",
             COLS - 10);

    put_text(19, 5, "최소 2명이 준비하면 시작할 수 있습니다.",
             COLS - 10);
}

static void draw_input(const ClientState *s,
                       const char *label)
{
    int row = LINES - 7;

    mvhline(row - 1, 2, ACS_HLINE, COLS - 4);

    if (s->submitted) {
        center_text(row + 1, "제출 완료 - 결과 대기 중",
                    C_GREEN);
        return;
    }

    if (!s->active_game ||
        now_ms() >= s->question_deadline_ms) {

        center_text(row + 1, "서버 결과 대기 중...",
                    C_TITLE);
        return;
    }

    put_text(row, 4, label, COLS - 8);

    attron(COLOR_PAIR(C_CYAN) | A_BOLD);

    mvprintw(row + 1, 4, "> ");

    int available = COLS - 9;
    size_t start = s->input_len;
    int width = 0;

    while (start > 0) {

        int w = wcwidth(s->input[start - 1]);

        if (w < 0)
            w = 0;

        if (width + w > available)
            break;

        width += w;
        start--;
    }

    addnwstr(s->input + start,
             (int)(s->input_len - start));

    addch('_');

    attroff(COLOR_PAIR(C_CYAN) | A_BOLD);
}

static void draw_malatang(const ClientState *s)
{
    section(8, s->game_type == GAME_MALATANG_EN
            ? "[ ENGLISH MALATANG ORDER ]"
            : "[ 마라탕 주문 접수! ]");

    put_text(9, 4,
             "주문 재료를 하나씩 입력하고 Enter를 누르세요.",
             COLS - 8);

    int cell_width = (COLS - 10) / 3;

    for (int i = 0; i < s->ingredient_count; i++) {

        int row = 11 + i / 3;
        int col = 4 + (i % 3) * cell_width;

        attron(COLOR_PAIR(C_TITLE));

        put_text(row, col, "[*]", 3);

        attroff(COLOR_PAIR(C_TITLE));

        put_text(row, col + 4,
                 s->ingredients[i],
                 cell_width - 5);
    }

    draw_input(s, "재료 입력:");
}

static void draw_guobaorou(const ClientState *s)
{
    section(8, "[ 꿔바로우 - 순서를 기억하세요! ]");

    int64_t elapsed =
        now_ms() - s->question_start_ms;

    int changed = s->flash_ms > 0
        ? (int)(elapsed / s->flash_ms) : 0;

    if (changed > s->fry_count)
        changed = s->fry_count;

    bool cooked[UI_MAX_CELLS + 1] = {false};

    for (int i = 0; i < changed; i++) {

        int cell = s->fry_sequence[i];

        if (cell >= 1 && cell <= UI_MAX_CELLS)
            cooked[cell] = true;
    }

    int start_x = (COLS - 32) / 2;

    for (int i = 0; i < UI_MAX_CELLS; i++) {

        int row = 10 + (i / 3) * 3;
        int col = start_x + (i % 3) * 11;

        int color = cooked[i + 1]
            ? C_COOKED : C_RAW;

        attron(COLOR_PAIR(color) | A_BOLD);

        mvprintw(row,     col, "         ");
        mvprintw(row + 1, col, "    %d    ", i + 1);

        attroff(COLOR_PAIR(color) | A_BOLD);
    }

    if (changed < s->fry_count) {

        center_text(LINES - 6,
                    "조리 중... 색상 변경 순서를 기억하세요.",
                    C_TITLE);
    } else {

        draw_input(s, "변경 순서 9자리 입력 후 Enter:");
    }
}

static void draw_chinese(const ClientState *s)
{
    section(8, "[ 중국인 손님 등장! ]");

    put_text(9, 4,
             "한자 3개에 해당하는 재료 번호를 입력하세요.",
             COLS - 8);

    char line[256];

    for (int i = 0; i < 3; i++) {

        snprintf(line, sizeof(line),
                 "%d. %s", i + 1,
                 s->chinese_words[i]);

        attron(COLOR_PAIR(C_CYAN) | A_BOLD);

        put_text(11, 5 + i * ((COLS - 10) / 3),
                 line, (COLS - 10) / 3 - 1);

        attroff(COLOR_PAIR(C_CYAN) | A_BOLD);
    }

    for (int i = 0; i < 4; i++) {

        snprintf(line, sizeof(line),
                 "[%d] %s",
                 i + 1, s->candidates[i]);

        put_text(13 + i / 2,
                 5 + (i % 2) * ((COLS - 10) / 2),
                 line, (COLS - 10) / 2 - 1);
    }

    draw_input(s, "정답 번호 3자리 입력 (예: 123):");
}

static void draw_complaint(const ClientState *s)
{
    center_text(8, "!! 컴플레인 발생 !!", C_RED);

    char line[600];

    snprintf(line, sizeof(line),
             "\"%s\"", s->complaint);

    attron(COLOR_PAIR(C_TITLE) | A_BOLD);

    put_text(10, 4, line, COLS - 8);

    attroff(COLOR_PAIR(C_TITLE) | A_BOLD);

    for (int i = 0; i < 3; i++) {

        snprintf(line, sizeof(line),
                 "[%c] \"%s\"", 'A' + i,
                 s->choices[i]);

        put_text(12 + i * 2, 4, line, COLS - 8);
    }

    if (s->submitted) {

        center_text(LINES - 6,
                    "답안 제출 완료!", C_GREEN);

    } else {

        center_text(LINES - 6,
                    "A / B / C 중 하나를 선택하세요.",
                    C_CYAN);
    }
}

static void draw_game(const ClientState *s)
{
    if (!s->question[0] || !s->game_type) {

        center_text(10, "새로운 주문 대기 중...",
                    C_TITLE);
        return;
    }

    int64_t deadline = s->question_deadline_ms;

    int seconds = remaining_seconds(deadline);

    attron(COLOR_PAIR(seconds <= 3 ? C_RED : C_GREEN)
           | A_BOLD);

    mvprintw(7, COLS - 17,
             "TIME ~%02ds", seconds);

    attroff(COLOR_PAIR(seconds <= 3 ? C_RED : C_GREEN)
            | A_BOLD);

    switch (s->game_type) {

    case GAME_MALATANG_KO:
    case GAME_MALATANG_EN:
        draw_malatang(s);
        break;

    case GAME_GUOBAOROU:
        draw_guobaorou(s);
        break;

    case GAME_CHINESE:
        draw_chinese(s);
        break;

    case GAME_COMPLAINT:
        draw_complaint(s);
        break;

    default:
        break;
    }
}

static void draw_break(const ClientState *s)
{
    center_text(8, "ROUND COMPLETE!", C_TITLE);
    center_text(10, "이번 영업 순위", C_CYAN);

    mvprintw(12, 5,
             "%-10s %-15s %-12s %-12s",
             "RANK", "PLAYER", "SHIFT", "TOTAL");

    for (int i = 0; i < s->ranking_count; i++) {

        const RankEntry *r = &s->ranking[i];

        int color = r->rank == 1 ? C_TITLE : C_WHITE;

        attron(COLOR_PAIR(color));

        mvprintw(14 + i, 5,
                 "%-10d P%-14d %-12d %-12d",
                 r->rank,
                 r->player_id,
                 r->shift_points,
                 r->total_points);

        attroff(COLOR_PAIR(color));
    }

    char line[100];

    snprintf(line, sizeof(line),
             "다음 영업까지 약 %d초",
             remaining_seconds(s->break_start_ms + 5000));

    center_text(LINES - 6, line, C_GREEN);
}

static void draw_final(const ClientState *s)
{
    center_text(8, "G A M E   O V E R", C_TITLE);
    center_text(10, "최종 영업 결과", C_CYAN);

    int order[UI_MAX_PLAYERS];
    int count = 0;

    for (int i = 0; i < UI_MAX_PLAYERS; i++) {

        if (s->participants[i])
            order[count++] = i;
    }

    /* 서버에서 받은 점수를 표시 순서대로 정렬 */
    for (int i = 0; i < count; i++) {

        for (int j = i + 1; j < count; j++) {

            if (s->scores[order[j]] >
                s->scores[order[i]]) {

                int tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
        }
    }

    int rank = 0;

    for (int i = 0; i < count; i++) {

        int p = order[i];

        if (i == 0 ||
            s->scores[p] != s->scores[order[i - 1]])
            rank = i + 1;

        int color = rank == 1 ? C_TITLE : C_WHITE;

        attron(COLOR_PAIR(color) | A_BOLD);

        mvprintw(13 + i * 2, 8,
                 "%d위   Player %d    %d점%s",
                 rank, p + 1, s->scores[p],
                 p + 1 == s->player_id ? " (YOU)" : "");

        attroff(COLOR_PAIR(color) | A_BOLD);
    }

    center_text(LINES - 6, "[Q] 게임 종료", C_GREEN);
}

void ui_draw(const ClientState *s)
{
    erase();

    if (LINES < 30 || COLS < 80) {

        mvprintw(0, 0,
                 "Please enlarge terminal (80x30).");
        refresh();
        return;
    }

    box(stdscr, 0, 0);

    draw_header(s);

    switch (s->screen) {

    case SCREEN_LOBBY:
        draw_lobby(s);
        break;

    case SCREEN_GAME:
        draw_game(s);
        break;

    case SCREEN_BREAK:
        draw_break(s);
        break;

    case SCREEN_FINAL:
        draw_final(s);
        break;

    case SCREEN_SPECTATOR:
        center_text(10, "이번 경기 미참가 상태입니다.",
                    C_TITLE);
        center_text(13, "[Q] 종료", C_WHITE);
        break;
    }

    mvhline(LINES - 4, 1, ACS_HLINE, COLS - 2);

    attron(COLOR_PAIR(s->connected ? C_GREEN : C_RED));

    mvprintw(LINES - 3, 3,
             "%s", s->connected ? "ONLINE" : "OFFLINE");

    attroff(COLOR_PAIR(s->connected ? C_GREEN : C_RED));

    mvprintw(LINES - 3, COLS - 15,
             "F10: EXIT");

    if (s->notice[0] &&
        now_ms() < s->notice_until_ms) {

        attron(COLOR_PAIR(C_TITLE) | A_BOLD);

        put_text(LINES - 3, 13,
                 s->notice, COLS - 30);

        attroff(COLOR_PAIR(C_TITLE) | A_BOLD);
    }

    put_text(LINES - 2, 3,
             s->status, COLS - 6);

    refresh();
}
