
#include "client.h"

#include <ncursesw/ncurses.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <time.h>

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
    static int initialized = 0;

    int rich = colored && COLORS >= 256 &&
               COLOR_PAIRS >= 256;

    if (rich && !initialized) {
        short fg, bg;
        pair_content(WALL, &fg, &bg);

        init_pair(249, 167, bg);
        init_pair(250, 173, bg);
        init_pair(251, 131, bg);
        init_pair(252, 88, bg);
        init_pair(253, 179, bg);
        init_pair(254, 223, bg);

        initialized = 1;
    }

    int red = rich ? 249 : MUTED;
    int amber = rich ? 250 : GOLD;
    int dark = rich ? 252 : MUTED;

    /* Pixel bands with embedded accents */
    for (int x = 0; x < COLS; x++) {

        int part = x % 8;
        int pair = part < 4 ? red : amber;

        style(pair, 0);

        mvaddnwstr(0, x, L"▀", 1);
        mvaddnwstr(LINES - 1, x, L"▄", 1);

        /* Small accents integrated into border */
        if (part == 1 || part == 5) {
            style(part == 1 ? red : dark, 0);

            mvaddnwstr(0, x, L"█", 1);
            mvaddnwstr(LINES - 1, x, L"█", 1);
        }
    }

    /* Side border */
    for (int y = 1; y < LINES - 1; y++) {

        int pair = (y / 2) % 2
            ? red : dark;

        style(pair, 0);

        mvaddnwstr(y, 0, L"█", 1);
        mvaddnwstr(y, COLS - 1, L"█", 1);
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













static void big_title(int y, int x, int w)
{
    static const char *font[6][5] = {
        {"10001","11011","10101","10001","10001"},
        {"01110","10001","11111","10001","10001"},
        {"10000","10000","10000","10000","11111"},
        {"11110","10001","11110","10001","11110"},
        {"11111","00100","00100","00100","00100"},
        {"11111","10000","11110","10000","11111"}
    };

    const char *letters = "MALBTE";
    const char *title = "MALA BATTLE";

    int total = 62;

    if (w < total + 2) {
        centered(y + 1, x, w, title, SIGN, 1);
        return;
    }

    int xx = x + (w - total) / 2;

    style(SIGN, 1);

    for (int i = 0; title[i]; i++) {
        if (title[i] == ' ') {
            xx += 3;
            continue;
        }

        const char *pos = strchr(letters, title[i]);
        if (!pos) continue;

        int g = (int)(pos - letters);

        for (int r = 0; r < 5; r += 2) {
            for (int c = 0; c < 5; c++) {
                int a = font[g][r][c] == '1';
                int b = r < 4 &&
                        font[g][r + 1][c] == '1';

                move(y + r / 2, xx + c);

                addnwstr(a && b ? L"█" :
                         a ? L"▀" :
                         b ? L"▄" : L" ", 1);
            }
        }

        xx += 6;
    }
}



static void arcade_text(int y, int x, int w,
                        const char *label, int pair)
{
    static const char *font[] = {
        "010101111101101", /* A */
        "110101110101110", /* B */
        "011100100100011", /* C */
        "110101101101110", /* D */
        "111100110100111", /* E */
        "111100110100100", /* F */
        "011100101101011", /* G */
        "101101111101101", /* H */
        "111010010010111", /* I */
        "001001001101010", /* J */
        "101101110101101", /* K */
        "100100100100111", /* L */
        "101111111101101", /* M */
        "101111111111101", /* N */
        "010101101101010", /* O */
        "110101110100100", /* P */
        "010101101111011", /* Q */
        "110101110101101", /* R */
        "011100010001110", /* S */
        "111010010010010", /* T */
        "101101101101111", /* U */
        "101101101101010", /* V */
        "101101111111101", /* W */
        "101101010101101", /* X */
        "101101010010010", /* Y */
        "111001010100111", /* Z */
        "111101101101111", /* 0 */
        "010110010010111", /* 1 */
        "110001010100111", /* 2 */
        "110001010001110", /* 3 */
        "101101111001001", /* 4 */
        "111100110001110", /* 5 */
        "011100111101111", /* 6 */
        "111001010010010", /* 7 */
        "111101111101111", /* 8 */
        "111101111001110"  /* 9 */
    };

    int n = (int)strlen(label);
    int total = n * 4 - 1;

    if (n == 0 || total > w) {
        centered(y + 1, x, w, label, pair, 1);
        return;
    }

    for (int i = 0; i < n; i++) {
        unsigned char c = label[i];

        if (!((c >= 'A' && c <= 'Z') ||
              (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') ||
               c == ' ')) {
            centered(y + 1, x, w, label, pair, 1);
            return;
        }
    }

    int xx = x + (w - total) / 2;
    style(pair, 1);

    for (int i = 0; i < n; i++) {
        char c = label[i];

        if (c >= 'a' && c <= 'z')
            c -= 'a' - 'A';

        if (c == ' ') {
            xx += 4;
            continue;
        }

        int g = c >= '0' && c <= '9'
            ? 26 + c - '0' : c - 'A';

        for (int r = 0; r < 5; r += 2) {
            for (int col = 0; col < 3; col++) {
                int a = font[g][r * 3 + col] == '1';
                int b = r < 4 &&
                    font[g][(r + 1) * 3 + col] == '1';

                move(y + r / 2, xx + col);

                addnwstr(a && b ? L"█" :
                         a ? L"▀" :
                         b ? L"▄" : L" ", 1);
            }
        }

        xx += 4;
    }
}




static unsigned ui_hash(unsigned x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}


static int game_top(void)
{
    if (LINES >= 46) return 17;
    if (LINES >= 42) return 16;
    if (LINES >= 38) return 14;

    return 13;
}

static int ingredient_spacing(void)
{
    return LINES >= 44 ? 2 : 1;
}

static int game_panel_height(const ClientState *s)
{
    switch (s->game_type) {

        case GAME_MALATANG_KO:
        case GAME_MALATANG_EN: {
            int rows = (s->ingredient_count + 2) / 3;

            if (rows < 1)
                rows = 1;

            int h = 6 +
                (rows - 1) * ingredient_spacing();

            return h < 10 ? 10 : h;
        }

        case GAME_GUOBAOROU:
            return LINES >= 40 ? 13 : 11;

        case GAME_COMPLAINT:
            return 12;

        default:
            return 12;
    }
}

static int game_input_y(const ClientState *s)
{
    return game_top() +
           game_panel_height(s) + 1;
}

static int game_card_height(const ClientState *s)
{
    int y = game_input_y(s);

    if (y + 5 <= LINES - 5)
        return 4;

    return 3;
}

static void pixel_divider(int y)
{
    for (int x = 6; x < COLS - 8; x += 4) {
        style(((x / 4) % 2 == 0) ? GOLD : MUTED, 0);
        mvaddnwstr(y, x, L"▄▄▄", 3);
    }
}



static void sparkle_shape(int y, int x, int type, int pair)
{
    if (y < 1 || y + 4 >= LINES - 1 ||
        x < 1 || x + 6 >= COLS - 1)
        return;

    style(pair, 0);

    switch (type % 3) {
        case 0:
            mvaddnwstr(y + 0, x + 3, L"█", 1);
            mvaddnwstr(y + 1, x + 2, L"███", 3);
            mvaddnwstr(y + 2, x + 1, L" ███ ", 5);
            mvaddnwstr(y + 3, x + 2, L"███", 3);
            mvaddnwstr(y + 4, x + 3, L"█", 1);

            mvaddnwstr(y + 1, x + 0, L"▪", 1);
            mvaddnwstr(y + 1, x + 6, L"▪", 1);
            mvaddnwstr(y + 3, x + 0, L"▪", 1);
            mvaddnwstr(y + 3, x + 6, L"▪", 1);
            break;

        case 1:
            mvaddnwstr(y + 0, x + 3, L"█", 1);
            mvaddnwstr(y + 1, x + 2, L"███", 3);
            mvaddnwstr(y + 2, x + 3, L"█", 1);
            mvaddnwstr(y + 3, x + 2, L"███", 3);
            mvaddnwstr(y + 4, x + 3, L"█", 1);

            mvaddnwstr(y + 1, x + 1, L"▪", 1);
            mvaddnwstr(y + 1, x + 5, L"▪", 1);
            mvaddnwstr(y + 3, x + 1, L"▪", 1);
            mvaddnwstr(y + 3, x + 5, L"▪", 1);
            break;

        default:
            mvaddnwstr(y + 0, x + 3, L"█", 1);
            mvaddnwstr(y + 1, x + 2, L"███", 3);
            mvaddnwstr(y + 2, x + 1, L"█████", 5);
            mvaddnwstr(y + 3, x + 2, L"███", 3);
            mvaddnwstr(y + 4, x + 3, L"█", 1);

            mvaddnwstr(y + 0, x + 0, L"▪", 1);
            mvaddnwstr(y + 0, x + 6, L"▪", 1);
            mvaddnwstr(y + 4, x + 0, L"▪", 1);
            mvaddnwstr(y + 4, x + 6, L"▪", 1);
            break;
    }
}



static void draw_dynamic_sparkles(const ClientState *s)
{
    unsigned tick = (unsigned)(time(NULL) / 3U);

    unsigned seed = ui_hash(
        tick * 971U +
        (unsigned)s->player_id * 173U +
        (unsigned)s->round * 211U +
        (unsigned)s->game_id * 257U +
        (unsigned)s->screen * 389U
    );

    int rich = colored && COLORS >= 256 && COLOR_PAIRS >= 256;
    int bright = rich ? 254 : GOLD;
    int soft   = rich ? 253 : MUTED;

    int top_panel = game_top();
    int input_y = game_input_y(s);

    /* 1) 좌우 베이지 박스 바깥쪽 */
    int side_min = top_panel + 2;
    int side_max = input_y - 3;
    if (side_max > side_min + 4) {
        unsigned a = ui_hash(seed + 17U);
        unsigned b = ui_hash(seed + 29U);

        int ly = side_min + (int)(a % (unsigned)(side_max - side_min));
        int ry = side_min + (int)(b % (unsigned)(side_max - side_min));

        sparkle_shape(ly, 2, a % 3, bright);
        sparkle_shape(ry, COLS - 8, b % 3, soft);
    }

    /* 3) 상단 제목 아래~베이지 박스 위 구간 */
    int top_gap_y = top_panel - 2;
    if (top_gap_y >= 9) {
        unsigned e = ui_hash(seed + 67U);
        int x = (COLS / 2) - 3 + (int)(e % 7U) - 3;

        /* 점수판/글씨 침범 방지 */
        if (x < 30) x = 30;
        if (x > COLS - 36) x = COLS - 36;

        sparkle_shape(top_gap_y, x, e % 3, bright);
    }
}



static int chef_level(int wins)
{
    if (wins >= 9) return 3;
    if (wins >= 6) return 2;
    if (wins >= 3) return 1;
    return 0;
}

static int own_chef_wins(const ClientState *s)
{
    int id = s->player_id - 1;

    if (id < 0 || id >= UI_MAX_PLAYERS)
        return 0;

    return s->chef_wins[id];
}

static const char *chef_level_name(int wins)
{
    switch (chef_level(wins)) {
        case 3: return "LEGEND CHEF";
        case 2: return "MASTER CHEF";
        case 1: return "SKILLED CHEF";
        default: return "ROOKIE CHEF";
    }
}



static void header(const ClientState *s)
{
    corner_art();

    int w = COLS >= 100 ? COLS - 34 : COLS - 8;
    if (w > 80) w = 80;

    int x = (COLS - w) / 2;

    if (COLS >= 100) {
        lantern_art(x - 14);
        lantern_art(x + w + 1);
    }

    fill(2, x, 7, w, JADE);
    frame(2, x, 7, w, SIGN);

    centered(3, x, w, "RETRO HOT POT ARCADE", JADE, 1);
    big_title(4, x, w);
    centered(7, x, w, "H O T   P O T   H O U S E", JADE, 0);

    draw_dynamic_sparkles(s);

    int info_y = s->screen == SCREEN_GAME
        ? game_top() - 4
        : (s->screen == SCREEN_LOBBY ? 11 : 9);

    int score_y = s->screen == SCREEN_GAME
        ? game_top() - 3 : 10;

    char line[128];

    snprintf(line, sizeof(line),
             "CHEF %02d  /  %s",
             s->player_id, shift(s->round));

    text_at(info_y,
            6, COLS - 28, line, WALL, 1);

    if (s->screen == SCREEN_GAME) {
        snprintf(line, sizeof(line),
                 "SHIFT ~%02ds",
                 seconds(s->shift_start_ms + 60000));
        text_at(info_y, COLS - 20, 14, line, GOLD, 1);
    }

    if (s->round > 0) {
        int cell = (COLS - 12) / 4;

        for (int i = 0; i < UI_MAX_PLAYERS; i++) {
            if (!s->participants[i]) continue;

            snprintf(line, sizeof(line),
                     "P%d  |  %d점%s",
                     i + 1, s->scores[i],
                     i + 1 == s->player_id ? " *" : "");


            int sx = 6 + i * cell;
            int sw = cell - 1;

            int sp = i + 1 == s->player_id
                ? JADE : WALL;

            snprintf(line, sizeof(line),
                     "P%d:%d%s",
                     i + 1, s->scores[i],
                     i + 1 == s->player_id ? "*" : "");

            fill(score_y, sx, 1, sw, sp);

            centered(score_y, sx, sw, line, sp, 1);

        }
    }

    style(MUTED, 0);
    pixel_divider(
        s->screen == SCREEN_GAME
        ? game_top() - 2 :
        (s->screen == SCREEN_LOBBY ||
         s->screen == SCREEN_REACTION ? 12 : 11)
    );


}





/* =========================
   Lobby
   ========================= */






static int sprite_color(char c)
{
    const char *keys = "0WSDRGYO";
    const char *p = strchr(keys, c);
    return p ? (int)(p - keys) : 0;
}

static void character_sprite(
    int y, int x,
    const char *const *rows,
    int h, int w)
{
    static int ready = 0;

    if (!colored || COLORS < 256 ||
        COLOR_PAIRS < 224) {

        pixel_art(y, x, rows, h, w, PAPER);
        return;
    }

    if (!ready) {
        short palette[8] = {
            230, 231, 216, 235,
            131, 65, 227, 166
        };

        short fg;
        pair_content(PAPER, &fg, &palette[0]);

        for (int a = 0; a < 8; a++) {
            for (int b = 0; b < 8; b++) {
                init_pair(160 + a * 8 + b,
                          palette[a], palette[b]);
            }
        }

        ready = 1;
    }

    for (int r = 0; r < h; r += 2) {
        for (int c = 0; c < w; c++) {

            int a = c < (int)strlen(rows[r])
                ? sprite_color(rows[r][c]) : 0;

            int b = r + 1 < h &&
                    c < (int)strlen(rows[r + 1])
                ? sprite_color(rows[r + 1][c]) : 0;

            style(160 + a * 8 + b, 0);

            move(y + r / 2, x + c);
            addnwstr(L"▀", 1);
        }
    }
}


static void trophy_art(int y, int x)
{
    static const char *rows[] = {
        "00LLLLLLLLLLLL00",
        "00LYYYYYYYYYYS00",
        "YYLYYYYYYYYYYSYY",
        "Y0LYYYYYYYYYYS0Y",
        "Y0LYYYYYYYYYYS0Y",
        "YYYYYYYYYYYYYYYY",
        "00LYYYYYYYYYS000",
        "000YYYYYYYYS0000",
        "0000YYYYYYS00000",
        "00000YYYYS000000",
        "000000YS00000000",
        "000000YS00000000",
        "00000LYYS0000000",
        "0000YYYYYS000000",
        "000DDDDDDDD00000",
        "000DDDDDDDD00000"
    };

    if (!colored || COLORS < 256 ||
        COLOR_PAIRS < 249) {

        static const char *fallback[] = {
            "00YYYYYYYYYYYY00",
            "YYYYYYYYYYYYYYYY",
            "Y0YYYYYYYYYYYY0Y",
            "Y0YYYYYYYYYYYY0Y",
            "YYYYYYYYYYYYYYYY",
            "00YYYYYYYYYY0000",
            "000YYYYYYYY00000",
            "0000YYYYYY000000",
            "00000YYYY0000000",
            "000000YY00000000",
            "000000YY00000000",
            "00000YYYY0000000",
            "000DDDDDDDD00000",
            "000DDDDDDDD00000"
        };

        character_sprite(y, x, fallback, 14, 16);
        return;
    }

    static int ready = 0;
    const char *keys = "0YLSD";

    if (!ready) {
        short palette[5] = {
            230, 178, 222, 136, 235
        };

        short fg;
        pair_content(PAPER, &fg, &palette[0]);

        for (int a = 0; a < 5; a++)
            for (int b = 0; b < 5; b++)
                init_pair(224 + a * 5 + b,
                          palette[a], palette[b]);

        ready = 1;
    }

    for (int r = 0; r < 16; r += 2) {
        for (int c = 0; c < 16; c++) {
            int a = strchr(keys, rows[r][c]) - keys;
            int b = strchr(keys, rows[r+1][c]) - keys;

            style(224 + a * 5 + b, 0);
            move(y + r / 2, x + c);
            addnwstr(L"▀", 1);
        }
    }
}

static void chef_art(int y, int x, int variant, int wins);


static void medium_nickname(
    int y, int x, int w, const char *name)
{
    static const char *digits[] = {
        "111101101111",
        "010110010111",
        "110001110111",
        "110011001110",
        "101111001001",
        "111100111011",
        "100111101111",
        "111001010010",
        "111111101111",
        "111101111001"
    };

    /* Compact arcade lettering for P1, P2 etc. */
    if (strlen(name) == 2 &&
        (name[0] == 'p' || name[0] == 'P') &&
        name[1] >= '0' && name[1] <= '9' &&
        w >= 9) {

        const char *glyphs[2] = {
            "110101110100",
            digits[name[1] - '0']
        };

        int xx = x + (w - 7) / 2;

        style(TILE, 0);

        for (int g = 0; g < 2; g++) {

            for (int c = 0; c < 3; c++) {

                int a = glyphs[g][c] == '1';
                int b = glyphs[g][3 + c] == '1';
                int d = glyphs[g][6 + c] == '1';
                int e = glyphs[g][9 + c] == '1';

                int cx = xx + g * 4 + c;

                if (a)
                    mvaddnwstr(y, cx, L"▄", 1);

                mvaddnwstr(y + 1, cx,
                    b && d ? L"█" :
                    b ? L"▀" :
                    d ? L"▄" : L" ", 1);

                if (e)
                    mvaddnwstr(y + 2, cx, L"▀", 1);
            }
        }

    } else {
        centered(y + 1, x, w,
                 name, TILE, 1);
    }
}

static void lobby(const ClientState *s)
{
    int w = COLS - 12;
    if (w > 92) w = 92;

    int x = (COLS - w) / 2;
    int y = 14;

    int h = LINES >= 38 ? 15 :
            LINES >= 36 ? 14 : 13;

    int divider = x + w / 2;
    int roomy = h >= 14;

    fill(y, x, h, w, PAPER);


    button(y, x + 1, w - 2,
           "PREP STATION / GAME LOBBY", JADE);

    int lx = x + 3;
    int lw = w / 2 - 6;

    char line[128];

    snprintf(line, sizeof(line),
             "PLAYER NO. %02d", s->player_id);
    centered(y + 2, lx, lw, line, INK, 1);

    int name_y = y + (roomy ? 4 : 3);
    int name_x = lx + 2;
    int name_w = lw - 4;

    fill(name_y, name_x, 3, name_w, TILE);
    medium_nickname(name_y, name_x, name_w, s->nickname);

    int status_y = y + (roomy ? 8 : 7);
    int sw = 26;
    if (sw > lw) sw = lw;

    int sx = lx + (lw - sw) / 2;
    int pair = s->ready ? JADE : ALERT;

    const char *status =
        s->ready_pending ? "WAIT..." :
        s->ready ? "READY" : "WAITING";

    fill(status_y, sx, 3, sw, pair);
    centered(status_y + 1, sx, sw, status, pair, 1);

    centered(y + h - 2, lx, lw,
             "2 - 4 PLAYERS", INK, 1);

    style(INK, 0);
    mvvline(y + 2, divider, ACS_VLINE, h - 4);

    int rx = divider + 2;
    int rw = w / 2 - 4;

    int variant = s->player_id > 0
        ? (s->player_id - 1) % 4 : 0;

    int art_w = 28;
    int chef_y = y + (h >= 14 ? 2 : 1);

    chef_art(chef_y,
             rx + (rw - art_w) / 2,
             variant, own_chef_wins(s));

    centered(y + h - 2, rx, rw,
             variant == 1 ? "COOL CHEF" :
             variant == 2 ? "WOK MASTER" :
             variant == 3 ? "HAPPY CHEF" :
             "MASTER CHEF", INK, 1);

    int gap = 3;
    int bw = (w - 25) / 3;
    int bx = x + (w - bw * 3 - gap * 2) / 2;
    int by = y + h + 1;
    int button_h = LINES - 5 - by;
    if (button_h >= 3)
        button_h = 3;
    else
        button_h = 1;

    const char *labels[] = {
        s->ready ? "[R]  CANCEL" : "[R]  READY",
        "[S]  START",
        "[Q]  EXIT"
    };

    for (int i = 0; i < 3; i++) {
        int xx = bx + i * (bw + gap);
        int bp = i == 0 ? ALERT : JADE;

        fill(by, xx, button_h, bw, bp);
        centered(by + button_h / 2,
                 xx, bw, labels[i], bp, 1);
    }

    if (by + 4 < LINES - 5) {
        centered(by + 4, x, w,
                 "최소 2명 준비 완료 시 영업 시작",
                 GOLD, 1);
    }
}





/* =========================
   Input
   ========================= */

static void input_box(const ClientState *s,
                      const char *label)
{
    int y = game_input_y(s);
    int x = 6;
    int w = COLS - 46;

    fill(y, x, game_card_height(s), w, JADE);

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
    int top = game_top();
    int spacing = ingredient_spacing();

    panel(top, x, game_panel_height(s), w,
          s->game_type == GAME_MALATANG_EN
          ? "ENGLISH ORDER"
          : "HOT POT ORDER");

    text_at(top + 2, x + 3, w - 6,
            "주문 재료를 하나씩 입력하세요.",
            INK, 1);

    int cell = (w - 8) / 3;

    for (int i = 0; i < s->ingredient_count; i++) {
        int y = top + 4 + (i / 3) * spacing;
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
    int top = game_top();

    panel(top, x, game_panel_height(s), w,
          "GUOBAOROU / FRY STATION");

    centered(top + 2, x + 1, w - 2,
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
        int spacing = LINES >= 40 ? 3 : 2;
        int y = top + 4 + (i / 3) * spacing;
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
        fill(game_input_y(s), 6,
             game_card_height(s), COLS - 46, JADE);

        centered(game_input_y(s) + 1, 6, COLS - 46,
                 "조리 중... 순서를 기억하세요!",
                 JADE, 1);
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
    int top = game_top();

    panel(top, x, 12, w,
          "CHINESE GUEST");

    centered(top + 2, x + 1, w - 2,
             "한자에 해당하는 재료를 찾아주세요.",
             INK, 1);

    int cell = (w - 8) / 3;

    for (int i = 0; i < 3; i++) {
        int col = x + 3 + i * cell;

        fill(top + 4, col, 2, cell - 2, JADE);

        centered(top + 5, col, cell - 2,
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

        int y = top + 8 + i / 2;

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
    int top = game_top();

    panel(top, x, game_panel_height(s), w,
          "COMPLAINT EVENT");

    text_at(top + 2, x + 3, w - 6,
            "CUSTOMER / 손님", INK, 1);

    wrapped(top + 3, x + 3, w - 6, 3,
            s->complaint, PAPER);

    for (int i = 0; i < 3; i++) {
        int y = top + 6 + i * 2;

        char label[8];

        snprintf(label, sizeof(label),
                 "[%c]", 'A' + i);

        button(y, x + 3, 5, label, ALERT);

        wrapped(y, x + 10, w - 13, 2,
                s->choices[i], PAPER);
    }

    fill(game_input_y(s), 6,
         game_card_height(s), COLS - 46, JADE);

    int control_y = game_input_y(s)
                  + game_card_height(s) / 2;

    if (s->submitted) {
        button(control_y, 6, COLS - 46,
               "답안 제출 완료", JADE);
    } else if (now_ms() >= s->question_deadline_ms) {
        button(control_y, 6, COLS - 46,
               "입력 시간 종료", ALERT);
    } else {
        button(control_y, 6, COLS - 46,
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
        pot_art(19, (COLS - 24) / 2);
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

    button(game_top(), COLS - 20,
           14, timer, ALERT);
}

/* =========================
   Ranking
   ========================= */

static void ranking(const ClientState *s)
{
    int x = 6;
    int w = COLS - 12;

    panel(13, x, 12, w, "SHIFT COMPLETE");

    trophy_art(15, x + 3);

    centered(23, x + 2, 18,
             "GOOD SHIFT!", INK, 1);

    int tx = x + 22;
    int tw = w - 25;

    centered(15, tx, tw,
             "ROUND RANKING", INK, 1);

    centered(17, tx, tw,
             "RANK    PLAYER    SHIFT    TOTAL",
             INK, 1);

    for (int i = 0; i < s->ranking_count &&
                    i < UI_MAX_PLAYERS; i++) {

        const RankEntry *r = &s->ranking[i];

        char line[128];

        snprintf(line, sizeof(line),
                 "%d위      P%d       %+d       %d",
                 r->rank, r->player_id,
                 r->shift_points, r->total_points);

        button(19 + i, tx, tw, line,
               r->rank == 1 ? ALERT : TILE);
    }

    char line[128];

    snprintf(line, sizeof(line),
             "NEXT SHIFT / 다음 영업까지 약 %d초",
             seconds(s->break_start_ms + 5000));

    button(26, x + 5, w - 10, line, JADE);
}

static void final_result(const ClientState *s)
{
    int x = 6;
    int w = COLS - 12;

    panel(13, x, 13, w, "FINAL RESULT");

    trophy_art(15, x + 4);

    centered(23, x + 2, 20, "TOP CHEF", INK, 1);

    int order[UI_MAX_PLAYERS];
    int count = 0;

    for (int i = 0; i < UI_MAX_PLAYERS; i++)
        if (s->participants[i])
            order[count++] = i;

    for (int i = 0; i < count; i++) {
        for (int j = i + 1; j < count; j++) {
            if (s->scores[order[j]] > s->scores[order[i]]) {
                int tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
        }
    }

    int tx = x + 25;
    int tw = w - 28;

    fill(15, tx + 3, 3, tw - 6, JADE);
    arcade_text(15, tx + 3, tw - 6, "HALL OF FAME", JADE);

    int rank = 0;

    for (int i = 0; i < count; i++) {
        int player = order[i];

        if (i == 0 ||
            s->scores[player] != s->scores[order[i - 1]])
            rank = i + 1;

        char line[128];

        snprintf(line, sizeof(line),
                 "%d위   PLAYER %d   %d점%s",
                 rank, player + 1,
                 s->scores[player],
                 player + 1 == s->player_id ? " (YOU)" : "");

        int pair = rank == 1 ? ALERT : TILE;
        int row = 19 + i * 2;

        fill(row, tx, 2, tw, pair);
        centered(row, tx, tw, line, pair, 1);
    }

    button(27, x + 8, w - 16,
           "[Q] 게임 종료", JADE);
}

/* =========================
   Main drawing
   ========================= */


static void customer_art(int y, int x,
                         ReactionMood mood)
{
    static const char *happy[] = {
        "0000DDDDDDDD0000",
        "00DDDDDDDDDDDD00",
        "0DDDDDDDDDDDDDD0",
        "0DDDSSSSSSSSDDD0",
        "0DDSSSSSSSSSSDD0",
        "0DSSSSSSSSSSSSD0",
        "0DSSDSSSSSSDSSD0",
        "0DSDSDSSSSDSDSD0",
        "0DSSSSSSSSSSSSD0",
        "0DSSRSSSSSSRSSD0",
        "00DSSDDDDDDSSD00",
        "00DSSSDDDDSSSD00",
        "000DDSSSSSSDD000",
        "00000DDDDDD00000",
        "000GGGGGGGGGG000",
        "00GGGGGGGGGGGG00",
        "0GGGGGGGGGGGGGG0",
        "0GGGGGGGGGGGGGG0"
    };

    static const char *angry[] = {
        "0000DDDDDDDD0000",
        "00DDDDDDDDDDDD00",
        "0DDDDDDDDDDDDDD0",
        "0DDDSSSSSSSSDDD0",
        "0DDSSSSSSSSSSDD0",
        "0DSDSSSSSSSSDSD0",
        "0DSSDDSSSSDDSSD0",
        "0DSSDSSSSSSDSSD0",
        "0DSSDSSSSSSDSSD0",
        "0DSSRSSSSSSRSSD0",
        "00DSSSDDDDSSSD00",
        "00DSSDSSSSDSSD00",
        "000DDSSSSSSDD000",
        "00000DDDDDD00000",
        "000RRRRRRRRRR000",
        "00RRRRRRRRRRRR00",
        "0RRRRRRRRRRRRRR0",
        "0RRRRRRRRRRRRRR0"
    };

    static const char *neutral[] = {
        "0000DDDDDDDD0000",
        "00DDDDDDDDDDDD00",
        "0DDDDDDDDDDDDDD0",
        "0DDDSSSSSSSSDDD0",
        "0DDSSSSSSSSSSDD0",
        "0DSSSSSSSSSSSSD0",
        "0DSSDSSSSSSDSSD0",
        "0DSSDSSSSSSDSSD0",
        "0DSSSSSSSSSSSSD0",
        "0DSSSSSSSSSSSSD0",
        "00DSSDDDDDDSSD00",
        "00DSSSSSSSSSSD00",
        "000DDSSSSSSDD000",
        "00000DDDDDD00000",
        "000GGGGGGGGGG000",
        "00GGGGGGGGGGGG00",
        "0GGGGGGGGGGGGGG0",
        "0GGGGGGGGGGGGGG0"
    };

    const char *const *rows =
        mood == REACTION_SUCCESS ? happy :
        mood == REACTION_FAIL ? angry : neutral;

    character_sprite(y, x, rows, 18, 16);
}

static void chef_art(int y, int x, int variant, int wins)
{
    static const char *normal[] = {
        "0000DDDDDDDD0000",
        "00DDWWWWWWWWDD00",
        "0DWWWWWWWWWWWWD0",
        "0DWWWWWWWWWWWWD0",
        "00DDWWWWWWWWDD00",
        "00DWWWWWWWWWWD00",
        "00DDDDDDDDDDDD00",
        "00DSSSSSSSSSSD00",
        "0DSSDDSSSSDDSSD0",
        "0DSSDDSSSSDDSSD0",
        "0DSSSSSOOSSSSSD0",
        "0DSSDDSSSSDDSSD0",
        "00DSSDDDDDDSSD00",
        "000DDSSSSSSDD000",
        "00DWWWRRWWWWD000",
        "0DSWWWRRWWWWSD00",
        "00DWWDWWWDWWD000",
        "00DWWWWWWWWWD000",
        "000DDDDDDDDD0000",
        "000DDD00DDD00000"
    };

    static const char *cool[] = {
        "0000DDDDDDDD0000",
        "00DDWWWWWWWWDD00",
        "0DWWWWWWWWWWWWD0",
        "0DWWWWWWWWWWWWD0",
        "00DDWWWWWWWWDD00",
        "00DWWWWWWWWWWD00",
        "00DDDDDDDDDDDD00",
        "00DSSSSSSSSSSD00",
        "0DDDDDDSSDDDDDD0",
        "0DDWDDDDDDWDDDD0",
        "0DDDDDDSSDDDDDD0",
        "0DSSSSSOOSSSSSD0",
        "00DSSDDDDDDSSD00",
        "000DDSSSSSSDD000",
        "00DWWWRRWWWWD000",
        "0DSWWWRRWWWWSD00",
        "00DWWDWWWDWWD000",
        "00DWWWWWWWWWD000",
        "000DDDDDDDDD0000",
        "000DDD00DDD00000"
    };

    static const char *cooking[] = {
        "0000DDDDDDDD000000000000",
        "00DDWWWWWWWWDD0000000000",
        "0DWWWWWWWWWWWWD000000000",
        "0DWWWWWWWWWWWWD000000000",
        "00DDWWWWWWWWDD0000000000",
        "00DWWWWWWWWWWD0000000000",
        "00DDDDDDDDDDDD000000Y000",
        "00DSSSSSSSSSSD0000G00000",
        "0DSSDDSSSSDDSSD000000O00",
        "0DSSDDSSSSDDSSD000Y00000",
        "0DSSSSSOOSSSSSD000000000",
        "0DSSSDDDDDDSSSD000G0O000",
        "00DSSSDDDDSSSD000OOOOOO0",
        "000DDSSSSSSDD000DDDDDDDD",
        "00DWWWRRWWWD000DDDDDDDD0",
        "0DSWWWRRWWWSSSDDDDDDDD00",
        "00DWWDWWWWWD0000DDDDD000",
        "00DWWWWWWWWD00000YOY0000",
        "000DDDDDDDD000000OYO0000",
        "000DDD00DDD0000000O00000"
    };


    const char *const *rows =
        variant == 1 ? cool :
        variant == 2 ? cooking : normal;

    char canvas[20][29];
    const char *output[20];

    int offset = variant == 2 ? 2 : 6;

    for (int r = 0; r < 20; r++) {
        memset(canvas[r], '0', 28);
        canvas[r][28] = '\0';
        output[r] = canvas[r];

        for (int col = 0;
             rows[r][col] && col + offset < 28;
             col++) {

            canvas[r][col + offset] = rows[r][col];
        }
    }

    /* Fourth player: cheerful chef. */
    if (variant == 3) {

        static const char *face[] = {
            "0DSSSDSSSSDSSSD0",
            "0DSSDSSSSSSDSSD0",
            "0DRRSSSSSSRRSSD0",
            "0DSSSDDDDDDSSSD0",
            "00DSSSWWWWSSSD00"
        };

        for (int r = 0; r < 5; r++) {
            memcpy(canvas[8 + r] + offset,
                   face[r], 16);
        }

        for (int r = 14; r <= 17; r++) {
            for (int col = 0; col < 28; col++) {
                if (canvas[r][col] == 'R')
                    canvas[r][col] = 'Y';
            }
        }
    }

    /* Hat expands sideways, not upwards. */
    int level = chef_level(wins);
    int center = offset + 8;

    int widths[5] = {
        8 + level * 2,
        12 + level * 2,
        14 + level * 2,
        14 + level * 2,
        12 + level * 2
    };

    for (int r = 0; r < 5; r++) {

        memset(canvas[r], '0', 28);

        int width = widths[r];
        int left = center - width / 2;
        int right = left + width - 1;

        if (left < 0) left = 0;
        if (right > 27) right = 27;

        for (int col = left; col <= right; col++) {

            canvas[r][col] =
                r == 0 ||
                col == left ||
                col == right
                ? 'D' : 'W';
        }
    }

    /* Golden accents at maximum level. */
    if (level == 3) {

        if (center - 12 >= 0)
            canvas[1][center - 12] = 'Y';

        if (center + 12 < 28)
            canvas[3][center + 12] = 'Y';
    }

    character_sprite(y, x, output, 20, 28);
}


static void reaction_effect(int y, int x,
                            ReactionMood mood)
{
    static const char *anger[] = {
        "0R000R0",
        "0R000R0",
        "RRR0RRR",
        "0000000",
        "RRR0RRR",
        "0R000R0",
        "0R000R0",
        "0000000"
    };

    static const char *spark[] = {
        "000Y000",
        "000Y000",
        "00YYY00",
        "YYYYYYY",
        "00YYY00",
        "000Y000",
        "000Y000",
        "0000000"
    };

    if (mood == REACTION_FAIL)
        character_sprite(y, x, anger, 8, 7);

    if (mood == REACTION_SUCCESS)
        character_sprite(y, x, spark, 8, 7);
}

static void draw_reaction(const ClientState *s)
{
    int x = 6;
    int w = COLS - 12;
    int y = 14;

    int reaction_bottom = y + 12;
    int reaction_divider = LINES - 6;

    int wait_y =
        (reaction_bottom + reaction_divider) / 2;

    if (wait_y < reaction_bottom + 1)
        wait_y = reaction_bottom + 1;

    if (wait_y > reaction_divider - 2)
        wait_y = reaction_divider - 2;

    panel(y, x, 13, w, "CUSTOMER REACTION");

    ReactionMood mood = s->reaction_mood;

    customer_art(y + 2, x + 4, mood);
    reaction_effect(y + 1, x + 21, mood);

    centered(y + 11, x + 3, 18,
             "CUSTOMER", INK, 1);

    int bx = x + 29;
    int bw = w - 32;

    /* Full chef sprite when dialogue has enough room. */
    if (COLS >= 120 && bw >= 76) {

        bw -= 30;

        int variant = s->player_id > 0
            ? (s->player_id - 1) % 4 : 0;

        int wins = own_chef_wins(s);
        int cx = x + w - 30;

        chef_art(y + 1, cx, variant, wins);

        centered(y + 11, cx, 28,
                 chef_level_name(wins), INK, 1);
    }

    fill(y + 2, bx, 8, bw, TILE);
    frame(y + 2, bx, 8, bw, INK);

    text_at(y + 3, bx + 2, bw - 4,
             "CUSTOMER SAYS...", TILE, 1);

    wrapped(y + 5, bx + 2, bw - 4, 4,
            s->reaction_text, TILE);

    button(y + 11, bx, bw,
           mood == REACTION_SUCCESS ?
           "GOOD JOB, CHEF!" :
           mood == REACTION_FAIL ?
           "ORDER FAILED" : "ORDER RESULT",
           mood == REACTION_FAIL ? ALERT : JADE);

    centered(wait_y, x, w,
             "다음 주문을 준비하고 있습니다...",
             WALL, 1);

    int total = s->reaction_duration_ms;

    if (total <= 0) total = 2200;

    int64_t remaining =
        s->reaction_until_ms - now_ms();

    if (remaining < 0) remaining = 0;
    if (remaining > total) remaining = total;

    int bar_w = w / 2;
    int bar_x = (COLS - bar_w) / 2;

    fill(wait_y + 1, bar_x, 1, bar_w, JADE);

    int filled = (int)(remaining * bar_w / total);

    if (filled > 0)
        fill(wait_y + 1, bar_x, 1, filled, ALERT);
}



static void compact_chef_face(
    int y, int x, int variant,
    int wins, int compact)
{
    char pixels[8][21];
    const char *rows[8];

    int height = compact ? 6 : 8;
    int hat_rows = compact ? 2 : 3;

    for (int r = 0; r < 8; r++) {
        memset(pixels[r], '0', 20);
        pixels[r][20] = '\0';
        rows[r] = pixels[r];
    }

    int growth = wins;

    if (growth < 0) growth = 0;
    if (growth > 9) growth = 9;

    int hat = 10 + growth;

    /* White chef hat with dark outline. */

    for (int r = 0; r < hat_rows; r++) {

        int width = r == 0 ? hat - 4 : hat;
        int left = (20 - width) / 2;
        int right = left + width - 1;

        for (int c = left; c <= right; c++) {

            if (c == left || c == right)
                pixels[r][c] = 'D';
            else
                pixels[r][c] = 'W';
        }
    }

    /* More skin, less black beard. */

    const char *face[] = {
        "DSSSSSSSSSSD",
        "DSDSSSSSSD SD",
        "DSSSSOOSSSSD",
        "DSSSSDDSSSSD",
        "0DSSSSSSSSD0"
    };

    const char *eyes =
        variant == 1 ? "DSDDDSSDDD SD" :
        variant == 3 ? "DSSDSSSSDSSD" :
                       "DSDSSSSSSD SD";

    int face_h = height - hat_rows;

    for (int r = 0; r < face_h; r++) {

        int source = r;

        if (compact && r == face_h - 1)
            source = 4;

        const char *line =
            source == 1 ? eyes : face[source];

        int c = 0;

        for (int i = 0; line[i] && c < 12; i++) {

            if (line[i] == ' ')
                continue;

            pixels[hat_rows + r][4 + c] = line[i];
            c++;
        }
    }

    if (wins >= 9) {
        pixels[1][9] = 'Y';
        pixels[1][10] = 'Y';
    }

    character_sprite(y, x, rows, height, 20);
}


static int lower_game_divider_y(
    const ClientState *s)
{
    int y = game_input_y(s)
          + game_card_height(s) + 1;

    if (y > LINES - 5)
        y = LINES - 5;

    return y;
}

static void gameplay_lower_divider(
    const ClientState *s)
{
    int y = lower_game_divider_y(s);

    if (!s->game_type || !s->question[0]) {
        pixel_divider(LINES - 5);
        return;
    }

    pixel_divider(y);
}

static void gameplay_chef(const ClientState *s)
{
    if (!s->game_type || !s->question[0])
        return;

    int variant = s->player_id > 0
        ? (s->player_id - 1) % 4 : 0;

    int wins = own_chef_wins(s);
    int level = chef_level(wins);

    int h = game_card_height(s);

    /* Same top and bottom as input box. */
    int y = game_input_y(s);
    int x = COLS - 38;
    int w = 32;

    fill(y, x, h, w, PAPER);

    compact_chef_face(
        y, x + 1, variant, wins, h == 3
    );

    int tx = x + 21;
    int tw = 10;

    char line[32];

    centered(y, tx, tw,
             "CHEF", INK, 1);

    snprintf(line, sizeof(line),
             "LV %02d", level + 1);

    centered(y + 1, tx, tw,
             line, INK, 1);

    snprintf(line, sizeof(line),
             "WINS %d", wins);

    centered(y + 2, tx, tw,
             line, INK, 1);
}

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
            gameplay_lower_divider(s);
            gameplay_chef(s);
            break;

        case SCREEN_REACTION:
            draw_reaction(s);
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
    int footer_y = LINES - 4;

    if (s->screen == SCREEN_REACTION)
        footer_y = LINES - 5;

    if (s->screen != SCREEN_GAME)
        pixel_divider(footer_y - 1);

    button(footer_y, 6, 12,
           s->connected ? "ONLINE" : "OFFLINE",
           s->connected ? JADE : ALERT);

    button(footer_y, COLS - 21, 15,
           "F10 : EXIT", SIGN);

    if (s->notice[0] &&
        now_ms() < s->notice_until_ms) {

        text_at(footer_y, 20, COLS - 41,
                s->notice, GOLD, 1);
    }

    text_at(footer_y + 1, 6, COLS - 12,
            s->status, WALL, 0);

    refresh();
}
