
#include "client.h"

#include <ncursesw/ncurses.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

enum {
    WALL = 1,
    GOLD,
    PAPER,
    INK,
    JADE,
    SIGN,
    ALERT,
    RAW,
    COOKED,
    TILE,
    MUTED
};

static int colored = 0;

static void style(int pair, int bold)
{
    attrset((colored ? COLOR_PAIR(pair) : A_NORMAL)
            | (bold ? A_BOLD : 0));
}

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

        if (COLOR_PAIRS > MUTED) {
            colored = 1;

            short red = COLOR_RED;
            short gold = COLOR_YELLOW;
            short cream = COLOR_WHITE;
            short jade = COLOR_GREEN;
            short ink = COLOR_BLACK;
            short brown = COLOR_RED;
            short tile = COLOR_WHITE;
            short muted = COLOR_YELLOW;

            if (COLORS >= 256) {
                red = 131;
                gold = 227;
                cream = 230;
                jade = 65;
                ink = 235;
                brown = 94;
                tile = 223;
                muted = 180;

                if (can_change_color()) {
                    init_color(red, 659, 196, 224);
                    init_color(gold, 976, 902, 306);
                    init_color(cream, 961, 910, 792);
                    init_color(jade, 259, 400, 357);
                    init_color(ink, 149, 149, 149);
                    init_color(tile, 910, 839, 686);
                    init_color(muted, 839, 741, 447);
                }
            }

            init_pair(WALL, cream, red);
            init_pair(GOLD, gold, red);
            init_pair(PAPER, ink, cream);
            init_pair(INK, red, cream);
            init_pair(JADE, cream, jade);
            init_pair(SIGN, gold, jade);
            init_pair(ALERT, ink, gold);
            init_pair(RAW, ink, gold);
            init_pair(COOKED, cream, brown);
            init_pair(TILE, ink, tile);
            init_pair(MUTED, muted, red);

            bkgdset(' ' | COLOR_PAIR(WALL));
        }
    }
}

void ui_shutdown(void)
{
    endwin();
}

static int width_of(const char *str)
{
    wchar_t buf[2048];

    size_t n = mbstowcs(buf, str, 2047);

    if (n == (size_t)-1)
        return (int)strlen(str);

    buf[n] = L'\0';

    int width = wcswidth(buf, n);

    return width < 0 ? (int)n : width;
}

static void text_at(int y, int x, int width,
                    const char *str, int pair, int bold)
{
    if (y < 0 || y >= LINES ||
        x < 0 || x >= COLS || width <= 0)
        return;

    if (width > COLS - x - 1)
        width = COLS - x - 1;

    wchar_t buf[2048];

    size_t n = mbstowcs(buf, str, 2047);

    if (n == (size_t)-1)
        return;

    buf[n] = L'\0';

    style(pair, bold);
    move(y, x);

    int used = 0;

    for (size_t i = 0; i < n; i++) {
        int w = wcwidth(buf[i]);

        if (w < 0)
            continue;

        if (used + w > width)
            break;

        addnwstr(&buf[i], 1);
        used += w;
    }
}

static void fill(int y, int x, int h, int w, int pair)
{
    style(pair, 0);

    for (int i = 0; i < h; i++) {
        if (y + i >= 0 && y + i < LINES)
            mvhline(y + i, x, ' ', w);
    }
}

static void centered(int y, int x, int w,
                     const char *str, int pair, int bold)
{
    int offset = (w - width_of(str)) / 2;

    if (offset < 0)
        offset = 0;

    text_at(y, x + offset, w - offset,
            str, pair, bold);
}

static void frame(int y, int x, int h, int w, int pair)
{
    if (h < 2 || w < 2 ||
        y < 0 || x < 0 ||
        y + h > LINES || x + w > COLS)
        return;

    style(pair, 0);

    mvaddch(y, x, ACS_ULCORNER);
    mvhline(y, x + 1, ACS_HLINE, w - 2);
    mvaddch(y, x + w - 1, ACS_URCORNER);

    mvvline(y + 1, x, ACS_VLINE, h - 2);
    mvvline(y + 1, x + w - 1, ACS_VLINE, h - 2);

    mvaddch(y + h - 1, x, ACS_LLCORNER);
    mvhline(y + h - 1, x + 1, ACS_HLINE, w - 2);
    mvaddch(y + h - 1, x + w - 1, ACS_LRCORNER);
}

static void button(int y, int x, int w,
                   const char *label, int pair)
{
    if (w <= 0)
        return;

    fill(y, x, 1, w, pair);
    centered(y, x, w, label, pair, 1);
}

static void panel(int y, int x, int h, int w,
                  const char *title)
{
    fill(y, x, h, w, PAPER);
    frame(y, x, h, w, INK);

    int tw = width_of(title) + 6;

    if (tw > w - 4)
        tw = w - 4;

    int tx = x + (w - tw) / 2;

    button(y, tx, tw, title, ALERT);
}

static int seconds(int64_t deadline)
{
    int64_t left = deadline - now_ms();

    if (left <= 0)
        return 0;

    return (int)((left + 999) / 1000);
}

static const char *shift(int round)
{
    switch (round) {
        case 1: return "OPEN / 오픈 영업";
        case 2: return "MIDDLE / 미들 영업";
        case 3: return "CLOSE / 마감 영업";
        default: return "GAME LOBBY";
    }
}

/* UTF-8 safe wrapping */
static int wrapped(int y, int x, int width,
                   int max_lines, const char *str,
                   int pair)
{
    wchar_t buf[2048];

    size_t n = mbstowcs(buf, str, 2047);

    if (n == (size_t)-1)
        return 0;

    int row = 0;
    int used = 0;

    style(pair, 0);
    move(y, x);

    for (size_t i = 0; i < n; i++) {
        int w = wcwidth(buf[i]);

        if (buf[i] == L'\n' ||
            (w >= 0 && used + w > width)) {

            row++;
            used = 0;

            if (row >= max_lines)
                break;

            move(y + row, x);

            if (buf[i] == L'\n' ||
                buf[i] == L' ')
                continue;
        }

        if (w < 0)
            continue;

        addnwstr(&buf[i], 1);
        used += w;
    }

    return row + 1;
}

/* =========================
   Decorative artwork
   ========================= */


/* Pixel artwork using terminal half-block characters */

static int art_color(char c)
{
    switch (c) {
        case 'R': return 1;
        case 'Y': return 2;
        case 'G': return 3;
        case 'P': return 4;
        case 'T': return 5;
        case 'D': return 6;
        case 'O': return 7;
        default: return 0;
    }
}

static void pixel_art(int y, int x,
                      const char *const *rows,
                      int height, int width,
                      int background)
{
    static short palette[8];
    static int prepared = 0;

    if (!colored || COLOR_PAIRS < 160 || COLORS < 256) {
        for (int r = 0; r < height; r += 2) {
            for (int c = 0; c < width; c++) {
                char ch = c < (int)strlen(rows[r])
                    ? rows[r][c] : '0';

                if (ch == '0')
                    continue;

                int pair = WALL;

                switch (ch) {
                    case 'Y': pair = ALERT; break;
                    case 'G': pair = JADE; break;
                    case 'P': pair = PAPER; break;
                    case 'T': pair = TILE; break;
                    case 'D': pair = COOKED; break;
                    case 'O': pair = COOKED; break;
                    default: pair = WALL; break;
                }

                style(pair, 1);
                mvaddch(y + r / 2, x + c, '#');
            }
        }
        return;
    }

    short fg, bg;

    if (!prepared) {
        pair_content(WALL, &fg, &palette[1]);
        pair_content(ALERT, &fg, &palette[2]);
        pair_content(JADE, &fg, &palette[3]);
        pair_content(PAPER, &palette[6], &palette[4]);
        pair_content(TILE, &fg, &palette[5]);

        palette[7] = 166;
        prepared = 1;
    }

    pair_content(background, &fg, &bg);
    palette[0] = bg;
    int base = background == PAPER ? 96 : 32;

    for (int a = 0; a < 8; a++) {
        for (int b = 0; b < 8; b++) {
            init_pair((short)(base + a * 8 + b),
                      palette[a], palette[b]);
        }
    }

    for (int r = 0; r < height; r += 2) {

        int top_len = (int)strlen(rows[r]);

        int bottom_len = r + 1 < height
            ? (int)strlen(rows[r + 1]) : 0;

        for (int c = 0; c < width; c++) {

            int top = art_color(
                c < top_len ? rows[r][c] : '0');

            int bottom = art_color(
                c < bottom_len ? rows[r + 1][c] : '0');

            if (!top && !bottom)
                continue;

            int yy = y + r / 2;
            int xx = x + c;

            if (yy < 0 || yy >= LINES ||
                xx < 0 || xx >= COLS)
                continue;

            int pair = base + top * 8 + bottom;

            style(pair, 0);
            move(yy, xx);
            addnwstr(L"▀", 1);
        }
    }
}

static void lantern_art(int x)
{
    static const char *rows[] = {
        "000000Y000000",
        "000000Y000000",
        "0000YYYYY0000",
        "000YYYYYYY000",
        "00DOOOOOOOD00",
        "0DOROROROROD0",
        "DORRORORORROD",
        "DORRORORORROD",
        "DORRORORORROD",
        "0DOROROROROD0",
        "00DOOOOOOOD00",
        "000YYYYYYY000",
        "00000YYY00000",
        "00000Y0Y00000"
    };

    pixel_art(1, x, rows, 14, 13, WALL);
}





static void corner_art(void)
{
    style(GOLD, 0);

    for (int x = 0; x < COLS; x++) {
        move(0, x);
        addnwstr(L"▄", 1);

        move(LINES - 1, x);
        addnwstr(L"▀", 1);
    }

    for (int y = 1; y < LINES - 1; y++) {
        move(y, 0);
        addnwstr(L"▐", 1);

        move(y, COLS - 1);
        addnwstr(L"▌", 1);
    }
}










static void pot_art(int y, int x)
{
    static const char *rows[] = {
        "00000R0000R0000R00000000",
        "0000R0000R0000R000000000",
        "00000R0000R0000R00000000",
        "0000000000000000000D0D00",
        "000000000000000000D0D000",
        "000DDDDDDDDDDDDDDDTD0000",
        "0DDOOOOOOOOOOOOOOTODDD00",
        "DORRYPRGRRYYRGRPRRRROOD0",
        "DORRGRRYYPRRGRRYPRRROOD0",
        "0DDDDDDDDDDDDDDDDDDDDD00",
        "00GGGGGGGGGGGGGGGGGGG000",
        "000GGGGGGGGGGGGGGGGG0000",
        "0000GGTTTTTTTTTTTGG00000",
        "00000GGGGGGGGGGGGG000000",
        "000000DDDDDDDDDDD0000000",
        "000000000000000000000000"
    };

    pixel_art(y, x, rows, 16, 24, PAPER);
}






static void pixel_logo(int y, int x, int w)
{
    static const char *letters[] = {
        "MALA BATTLE"
    };

    static const char *glyphs[7][5] = {
        {"10001","11011","10101","10001","10001"},
        {"01110","10001","11111","10001","10001"},
        {"10000","10000","10000","10000","11111"},
        {"11110","10001","11110","10001","11110"},
        {"11111","00100","00100","00100","00100"},
        {"11111","10000","11110","10000","11111"},
        {"000","000","000","000","000"}
    };

    const char *name = letters[0];
    int total = 63;

    if (w < total) {
        centered(y + 1, x, w,
                 "M A L A   B A T T L E",
                 SIGN, 1);
        return;
    }

    int xx = x + (w - total) / 2;

    style(SIGN, 0);

    for (int i = 0; name[i]; i++) {
        int index;
        int gw = 5;

        switch (name[i]) {
            case 'M': index = 0; break;
            case 'A': index = 1; break;
            case 'L': index = 2; break;
            case 'B': index = 3; break;
            case 'T': index = 4; break;
            case 'E': index = 5; break;
            default: index = 6; gw = 3; break;
        }

        for (int r = 0; r < 5; r += 2) {
            for (int c = 0; c < gw; c++) {
                int top = glyphs[index][r][c] == '1';

                int bottom = r + 1 < 5 &&
                    glyphs[index][r + 1][c] == '1';

                const wchar_t *pixel =
                    top && bottom ? L"█" :
                    top ? L"▀" :
                    bottom ? L"▄" : L" ";

                move(y + r / 2, xx + c);
                addnwstr(pixel, 1);
            }
        }

        xx += gw + 1;
    }
}

static void header(const ClientState *s)
{
    corner_art();

    int w = COLS - 8;
    if (w > 76)
        w = 76;

    int x = (COLS - w) / 2;

    fill(2, x, 6, w, JADE);

    style(SIGN, 0);
    mvhline(2, x, ACS_HLINE, w);
    mvhline(7, x, ACS_HLINE, w);

    if (COLS >= 104) {
        int sign_w = COLS - 38;

        if (sign_w > 76)
            sign_w = 76;

        int sign_x = (COLS - sign_w) / 2;

        fill(2, x, 6, w, WALL);
        fill(2, sign_x, 6, sign_w, JADE);

        style(SIGN, 0);
        mvhline(2, sign_x, ACS_HLINE, sign_w);
        mvhline(7, sign_x, ACS_HLINE, sign_w);

        lantern_art(sign_x - 16);
        lantern_art(sign_x + sign_w + 3);

        centered(3, sign_x, sign_w,
                 "麻辣湯大戰", SIGN, 1);

        pixel_logo(4, sign_x, sign_w);
    } else {
        lantern_art(3);
        lantern_art(COLS - 16);

        int inner_x = 17;
        int inner_w = COLS - 34;

        centered(3, inner_x, inner_w,
                 "麻 辣 湯 大 戰", SIGN, 1);

        centered(5, inner_x, inner_w,
                 "M A L A   B A T T L E",
                 SIGN, 1);

        centered(6, inner_x, inner_w,
                 "HOT POT HOUSE", JADE, 0);
    }

    char line[128];

    snprintf(line, sizeof(line),
             "CHEF %02d  /  %s",
             s->player_id, shift(s->round));

    if (s->screen == SCREEN_LOBBY) {
        text_at(9, 6, COLS - 12,
                line, WALL, 1);
    } else {
        text_at(8, 6, COLS - 28,
                line, WALL, 1);
    }

    if (s->screen == SCREEN_GAME) {
        snprintf(line, sizeof(line),
                 "SHIFT ~%02ds",
                 seconds(s->shift_start_ms + 60000));

        text_at(8, COLS - 20, 14,
                line, GOLD, 1);
    }

    if (s->round > 0) {
        int cell = (COLS - 12) / 4;

        for (int i = 0; i < UI_MAX_PLAYERS; i++) {
            if (!s->participants[i])
                continue;

            snprintf(line, sizeof(line),
                     "P%d: %d점%s",
                     i + 1,
                     s->scores[i],
                     i + 1 == s->player_id ? " *" : "");

            button(9, 6 + i * cell,
                   cell - 1, line,
                   i + 1 == s->player_id
                   ? JADE : WALL);
        }
    }

    style(MUTED, 0);
    mvhline(10, 6, ACS_HLINE, COLS - 12);
}




/* =========================
   Lobby
   ========================= */




static void lobby(const ClientState *s)
{
    int w = COLS - 12;

    if (w > 90)
        w = 90;

    int x = (COLS - w) / 2;
    int y = 12;

    fill(y, x, 12, w, PAPER);
    fill(y, x, 1, w, JADE);

    centered(y, x, w,
             "營業準備  /  GAME LOBBY",
             JADE, 1);

    int divider = x + w / 2;

    int left_x = x + 4;
    int left_w = divider - left_x - 3;

    int right_x = divider + 3;
    int right_w = x + w - right_x - 3;

    char line[160];

    snprintf(line, sizeof(line),
             "PLAYER NO. %02d", s->player_id);

    text_at(y + 2, left_x, left_w,
            line, INK, 1);

    text_at(y + 4, left_x, left_w,
            s->nickname, PAPER, 1);

    int status_w = 16;

    if (status_w > left_w)
        status_w = left_w;

    button(y + 6, left_x, status_w,
           s->ready_pending ? "WAIT..." :
           s->ready ? "READY" : "WAITING",
           s->ready ? JADE : ALERT);

    text_at(y + 9, left_x, left_w,
            "2-4 PLAYERS", INK, 0);

    style(INK, 0);
    mvvline(y + 2, divider, ACS_VLINE, 8);

    int pot_x = right_x + (right_w - 24) / 2;

    pot_art(y + 2, pot_x);

    centered(y + 10, right_x, right_w,
             "招牌麻辣湯", INK, 1);

    int gap = 2;
    int bw = (w - gap * 2) / 3;

    int bx = x + (w - (bw * 3 + gap * 2)) / 2;
    int by = y + 12;

    fill(by, bx, 3, bw, ALERT);

    centered(by + 1, bx, bw,
             s->ready ? "[R] CANCEL" : "[R] READY",
             ALERT, 1);

    fill(by, bx + bw + gap, 3, bw, JADE);

    centered(by + 1, bx + bw + gap,
             bw, "[S] START", JADE, 1);

    fill(by, bx + 2 * (bw + gap), 3, bw, JADE);

    centered(by + 1, bx + 2 * (bw + gap),
             bw, "[Q] EXIT", JADE, 1);

    int info_y = LINES - 6;

    if (info_y < y + 15)
        info_y = y + 15;

    centered(info_y, x, w,
             "최소 2명 준비 완료 시 영업 시작",
             WALL, 0);
}




/* =========================
   Input
   ========================= */

static void input_box(const ClientState *s,
                      const char *label)
{
    int y = LINES - 8;
    int x = 6;
    int w = COLS - 12;

    fill(y, x, 3, w, JADE);

    if (s->submitted) {
        centered(y + 1, x, w,
                 "제출 완료 / 결과 대기 중",
                 JADE, 1);
        return;
    }

    if (!s->active_game ||
        now_ms() >= s->question_deadline_ms) {

        centered(y + 1, x, w,
                 "입력 종료 / 서버 판정 대기",
                 JADE, 1);
        return;
    }

    text_at(y, x + 2, w - 4,
            label, SIGN, 1);

    style(JADE, 1);
    mvaddstr(y + 1, x + 2, "> ");

    size_t start = s->input_len;
    int width = 0;
    int available = w - 7;

    while (start > 0) {
        int cw = wcwidth(s->input[start - 1]);

        if (cw < 0)
            cw = 0;

        if (width + cw > available)
            break;

        width += cw;
        start--;
    }

    addnwstr(s->input + start,
             (int)(s->input_len - start));

    addch('_');
}

/* =========================
   Game 1 : Malatang
   ========================= */

static void malatang(const ClientState *s)
{
    int x = 6;
    int w = COLS - 12;

    panel(12, x, 12, w,
          s->game_type == GAME_MALATANG_EN
          ? "ENGLISH ORDER"
          : "點菜單 / 마라탕 주문서");

    text_at(14, x + 3, w - 6,
            "주문 재료를 하나씩 입력하세요.",
            INK, 1);

    int cell = (w - 8) / 3;

    for (int i = 0; i < s->ingredient_count; i++) {
        int y = 17 + i / 3;
        int col = x + 3 + (i % 3) * cell;

        char line[160];

        snprintf(line, sizeof(line),
                 "◆ %s", s->ingredients[i]);

        fill(y, col, 1, cell - 1, TILE);

        text_at(y, col + 1, cell - 3,
                line, TILE, 1);
    }

    input_box(s, "재료 입력 / ENTER");
}

/* =========================
   Game 2 : Guobaorou
   ========================= */

static void guobaorou(const ClientState *s)
{
    int x = 6;
    int w = COLS - 12;

    panel(12, x, 13, w,
          "鍋包肉 / 꿔바로우 조리대");

    centered(14, x + 1, w - 2,
             "색상이 변한 순서를 기억하세요!",
             INK, 1);

    int64_t elapsed =
        now_ms() - s->question_start_ms;

    int changed = s->flash_ms > 0
        ? (int)(elapsed / s->flash_ms) : 0;

    if (changed < 0)
        changed = 0;

    if (changed > s->fry_count)
        changed = s->fry_count;

    bool cooked[UI_MAX_CELLS + 1] = {false};

    for (int i = 0; i < changed; i++) {
        int cell = s->fry_sequence[i];

        if (cell >= 1 && cell <= UI_MAX_CELLS)
            cooked[cell] = true;
    }

    int start_x = (COLS - 38) / 2;

    for (int i = 0; i < UI_MAX_CELLS; i++) {
        int y = 16 + (i / 3) * 3;
        int col = start_x + (i % 3) * 13;

        int pair = cooked[i + 1]
            ? COOKED : RAW;

        char num[16];

        snprintf(num, sizeof(num), "%d", i + 1);

        fill(y, col, 2, 12, pair);
        centered(y + 1, col, 12,
                 num, pair, 1);
    }

    if (changed < s->fry_count) {
        button(LINES - 7, 6, COLS - 12,
               "조리 중... 순서를 기억하세요!",
               ALERT);
    } else {
        input_box(s, "순서 9자리 입력 / ENTER");
    }
}

/* =========================
   Game 3 : Chinese guest
   ========================= */

static void chinese(const ClientState *s)
{
    int x = 6;
    int w = COLS - 12;

    panel(12, x, 12, w,
          "貴客到來 / 중국인 손님");

    centered(14, x + 1, w - 2,
             "한자에 해당하는 재료를 찾아주세요.",
             INK, 1);

    int cell = (w - 8) / 3;

    for (int i = 0; i < 3; i++) {
        int col = x + 3 + i * cell;

        fill(16, col, 2, cell - 2, JADE);

        centered(17, col, cell - 2,
                 s->chinese_words[i],
                 SIGN, 1);
    }

    for (int i = 0; i < 4; i++) {
        char line[160];

        snprintf(line, sizeof(line),
                 "[%d] %s",
                 i + 1, s->candidates[i]);

        int col = x + 4 +
            (i % 2) * ((w - 8) / 2);

        int y = 20 + i / 2;

        text_at(y, col, (w - 10) / 2,
                line, PAPER, 1);
    }

    input_box(s, "정답 3자리 입력 / 예: 123");
}

/* =========================
   Game 4 : Complaint
   ========================= */

static void complaint(const ClientState *s)
{
    int x = 6;
    int w = COLS - 12;

    panel(12, x, 14, w,
          "!! 컴플레인 발생 !!");

    text_at(14, x + 3, w - 6,
            "CUSTOMER / 손님", INK, 1);

    wrapped(15, x + 3, w - 6, 3,
            s->complaint, PAPER);

    for (int i = 0; i < 3; i++) {
        int y = 18 + i * 2;

        char label[8];

        snprintf(label, sizeof(label),
                 "[%c]", 'A' + i);

        button(y, x + 3, 5, label, ALERT);

        wrapped(y, x + 10, w - 13, 2,
                s->choices[i], PAPER);
    }

    if (s->submitted) {
        button(LINES - 6, 6, COLS - 12,
               "답안 제출 완료", JADE);
    } else if (now_ms() >= s->question_deadline_ms) {
        button(LINES - 6, 6, COLS - 12,
               "입력 시간 종료", ALERT);
    } else {
        button(LINES - 6, 6, COLS - 12,
               "A / B / C 중 하나를 선택",
               JADE);
    }
}

/* =========================
   Game screen
   ========================= */

static void game(const ClientState *s)
{
    if (!s->game_type || !s->question[0]) {
        centered(17, 6, COLS - 12,
                 "새로운 주문을 기다리는 중...",
                 GOLD, 1);
        return;
    }

    char timer[32];

    snprintf(timer, sizeof(timer),
             "TIME ~%02ds",
             seconds(s->question_deadline_ms));

    switch (s->game_type) {
        case GAME_MALATANG_KO:
        case GAME_MALATANG_EN:
            malatang(s);
            break;

        case GAME_GUOBAOROU:
            guobaorou(s);
            break;

        case GAME_CHINESE:
            chinese(s);
            break;

        case GAME_COMPLAINT:
            complaint(s);
            break;

        default:
            break;
    }

    button(11, COLS - 20, 14, timer, ALERT);
}

/* =========================
   Ranking
   ========================= */

static void ranking(const ClientState *s)
{
    int x = 6;
    int w = COLS - 12;

    panel(12, x, 13, w,
          "營業結算 / ROUND RANKING");

    centered(14, x + 1, w - 2,
             "* 이번 영업 순위표 *",
             INK, 1);

    text_at(16, x + 4, w - 8,
            "RANK       PLAYER       SHIFT       TOTAL",
            INK, 1);

    for (int i = 0; i < s->ranking_count; i++) {
        const RankEntry *r = &s->ranking[i];

        char line[160];

        snprintf(line, sizeof(line),
                 "%-11dP%-12d%-12d%d",
                 r->rank,
                 r->player_id,
                 r->shift_points,
                 r->total_points);

        int pair = r->rank == 1 ? ALERT : TILE;

        fill(18 + i, x + 3, 1, w - 6, pair);

        text_at(18 + i, x + 4, w - 8,
                line, pair, r->rank == 1);
    }

    char line[128];

    snprintf(line, sizeof(line),
             "다음 영업까지 약 %d초",
             seconds(s->break_start_ms + 5000));

    button(26, x, w, line, JADE);
}

static void final_result(const ClientState *s)
{
    int x = 6;
    int w = COLS - 12;

    panel(12, x, 13, w,
          "今日結算 / FINAL RESULT");

    centered(14, x + 1, w - 2,
             "* * * 최고의 요리사 * * *",
             INK, 1);

    int order[UI_MAX_PLAYERS];
    int count = 0;

    for (int i = 0; i < UI_MAX_PLAYERS; i++) {
        if (s->participants[i])
            order[count++] = i;
    }

    for (int i = 0; i < count; i++) {
        for (int j = i + 1; j < count; j++) {
            if (s->scores[order[j]] >
                s->scores[order[i]]) {

                int temp = order[i];
                order[i] = order[j];
                order[j] = temp;
            }
        }
    }

    int rank = 0;

    for (int i = 0; i < count; i++) {
        int p = order[i];

        if (i == 0 ||
            s->scores[p] != s->scores[order[i - 1]])
            rank = i + 1;

        char line[160];

        snprintf(line, sizeof(line),
                 "%s %d위    Player %d    %d점%s",
                 rank == 1 ? "[王]" : "   ",
                 rank, p + 1, s->scores[p],
                 p + 1 == s->player_id
                 ? " (YOU)" : "");

        button(17 + i * 2, x + 4, w - 8,
               line, rank == 1 ? ALERT : TILE);
    }

    button(26, x, w, "[Q] 게임 종료", JADE);
}

/* =========================
   Main drawing
   ========================= */

void ui_draw(const ClientState *s)
{
    style(WALL, 0);
    erase();

    if (LINES < 34 || COLS < 80) {
        mvprintw(0, 0,
                 "Please enlarge terminal (80x34).");
        refresh();
        return;
    }

    fill(0, 0, LINES, COLS, WALL);
    header(s);

    switch (s->screen) {
        case SCREEN_LOBBY:
            lobby(s);
            break;

        case SCREEN_GAME:
            game(s);
            break;

        case SCREEN_BREAK:
            ranking(s);
            break;

        case SCREEN_FINAL:
            final_result(s);
            break;

        case SCREEN_SPECTATOR:
            panel(13, 8, 10, COLS - 16,
                  "SPECTATOR");

            centered(17, 8, COLS - 16,
                     "이번 경기 미참가 상태입니다.",
                     PAPER, 1);

            centered(20, 8, COLS - 16,
                     "[Q] 종료", INK, 1);
            break;
    }

    style(MUTED, 0);
    mvhline(LINES - 5, 5,
            ACS_HLINE, COLS - 10);

    button(LINES - 4, 6, 10,
           s->connected ? "ONLINE" : "OFFLINE",
           s->connected ? JADE : ALERT);

    button(LINES - 4, COLS - 19, 13,
           "F10 : EXIT", SIGN);

    if (s->notice[0] &&
        now_ms() < s->notice_until_ms) {

        text_at(LINES - 4, 19, COLS - 40,
                s->notice, GOLD, 1);
    }

    text_at(LINES - 3, 6, COLS - 12,
            s->status, WALL, 0);

    refresh();
}
