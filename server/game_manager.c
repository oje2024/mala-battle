#define _POSIX_C_SOURCE 200809L
#include "game_manager.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/random.h>

static struct timespec plus_ms(struct timespec t, long ms)
{
    t.tv_sec += ms / 1000;
    t.tv_nsec += (ms % 1000) * 1000000L;
    if (t.tv_nsec >= 1000000000L) { ++t.tv_sec; t.tv_nsec -= 1000000000L; }
    return t;
}
static int reached(struct timespec a, struct timespec b)
{
    return a.tv_sec > b.tv_sec || (a.tv_sec == b.tv_sec && a.tv_nsec >= b.tv_nsec);
}
static int before(struct timespec a, struct timespec b)
{
    return a.tv_sec < b.tv_sec || (a.tv_sec == b.tv_sec && a.tv_nsec < b.tv_nsec);
}
static int random_below(uint32_t limit, uint32_t *out)
{
    if (!limit || !out) return -1;
    uint32_t r, threshold = (uint32_t)(-limit) % limit;
    do {
        unsigned char *p = (unsigned char *)&r;
        size_t left = sizeof(r);
        while (left) {
            ssize_t n = getrandom(p, left, 0);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return -1;
            p += n; left -= (size_t)n;
        }
    } while (r < threshold);
    *out = r % limit;
    return 0;
}
static int choose_type(GameType *type)
{
    // For reproducible network tests only. Ordinary server uses random weights.
    const char *forced = getenv("MALA_TEST_GAME");
    if (forced && forced[0]) {
        if (!strcmp(forced, "MALATANG") ||
                !strcmp(forced, "MALATANG_KO")) {
                *type = GAME_MALATANG_KO;
                return 0;
            }

        if (!strcmp(forced, "MALATANG_EN")) {
                *type = GAME_MALATANG_EN;
                return 0;
            }
        if (!strcmp(forced, "GUOBAOROU")) { *type=GAME_GUOBAOROU; return 0; }
        if (!strcmp(forced, "CHINESE")) { *type=GAME_CHINESE; return 0; }
        if (!strcmp(forced, "COMPLAINT")) { *type=GAME_COMPLAINT; return 0; }
        errno=EINVAL; return -1;
    }
    uint32_t roll;
    if (random_below(RANDOM_WEIGHT_TOTAL, &roll)<0) return -1;
    if (roll < MALATANG_WEIGHT) {
        uint32_t en;
        if (random_below(100, &en)<0) return -1;
        *type = en < MALATANG_ENGLISH_PERCENT ? GAME_MALATANG_EN : GAME_MALATANG_KO;
    } else if (roll < MALATANG_WEIGHT + GUOBAOROU_WEIGHT) *type=GAME_GUOBAOROU;
    else if (roll < MALATANG_WEIGHT + GUOBAOROU_WEIGHT + CHINESE_WEIGHT) *type=GAME_CHINESE;
    else *type=GAME_COMPLAINT;
    return 0;
}
const char *game_manager_kind(GameType type)
{
    switch (type) {
        case GAME_MALATANG_KO: return "MALATANG_KO";
        case GAME_MALATANG_EN: return "MALATANG_EN";
        case GAME_GUOBAOROU: return "GUOBAOROU";
        case GAME_CHINESE: return "CHINESE";
        case GAME_COMPLAINT: return "COMPLAINT";
        default: return "UNKNOWN";
    }
}
int game_manager_begin(GameSession *s, uint32_t game_id)
{
    if (!s) { errno=EINVAL; return -1; }
    memset(s, 0, sizeof(*s));
    s->complaint_first_slot = -1;
    if (choose_type(&s->type)<0) return -1;
    long limit_ms = 0;
    switch(s->type) {
        case GAME_MALATANG_KO:
        case GAME_MALATANG_EN:
            if (malatang_generate(&s->order,s->type,MALATANG_MIN_INGREDIENTS)<0) return -1;
            for (int i=0;i<MAX_CLIENTS;i++) malatang_progress_reset(&s->progress[i]);
            limit_ms = malatang_time_limit(s->order.count)*1000L;
            // 영어 타자 게임만 3초 추가
            if (s->type == GAME_MALATANG_EN) {
                limit_ms += 3000L;
            }

            break;
        case GAME_GUOBAOROU:
            if (guobaorou_generate(&s->guobaorou)<0) return -1;
            limit_ms = (long)GUOBAOROU_CELL_COUNT * GUOBAOROU_FLASH_MS +
                       (long)GUOBAOROU_ANSWER_SECONDS*1000L;
            break;
        case GAME_CHINESE:
            if (chinese_generate(&s->chinese)<0) return -1;
            limit_ms = (long)CHINESE_ANSWER_SECONDS*1000L;
            break;
        case GAME_COMPLAINT:
            if (complaint_generate(&s->complaint)<0) return -1;
            limit_ms = (long)COMPLAINT_ANSWER_SECONDS*1000L;
            break;
        default: errno=EINVAL; return -1;
    }
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now)<0) return -1;
    s->answer_opens = now;
    if (s->type == GAME_GUOBAOROU)
        s->answer_opens = plus_ms(now, (long)GUOBAOROU_CELL_COUNT * GUOBAOROU_FLASH_MS);
    s->deadline=plus_ms(now,limit_ms);
    s->game_id=game_id;
    s->running=1;
    return 0;
}
static int append(char *out, size_t cap, size_t *used, const char *s)
{
    int n=snprintf(out+*used,cap-*used,"%s",s);
    if(n<0 || (size_t)n>=cap-*used) { errno=EMSGSIZE; return -1; }
    *used+=(size_t)n; return 0;
}
int game_manager_question(const GameSession *s, char *out, size_t cap)
{
    if (!s || !out || !cap || !s->running) { errno=EINVAL; return -1; }
    size_t used=0;
    out[0]='\0';
    char piece[128];
    if(s->type==GAME_MALATANG_KO || s->type==GAME_MALATANG_EN) {
        if(append(out,cap,&used,s->type==GAME_MALATANG_KO?"MALATANG_KO|":"MALATANG_EN|")<0) return -1;
        for(int i=0;i<s->order.count;i++) {
            if(i && append(out,cap,&used,",")<0) return -1;
            if(append(out,cap,&used,s->order.ingredient[i])<0) return -1;
        }
    } else if (s->type==GAME_GUOBAOROU) {
        if(append(out,cap,&used,"GUOBAOROU|")<0) return -1;
        for(int i=0;i<GUOBAOROU_CELL_COUNT;i++) {
            snprintf(piece,sizeof(piece),"%s%d",i?",":"",s->guobaorou.sequence[i]);
            if(append(out,cap,&used,piece)<0) return -1;
        }
        snprintf(piece,sizeof(piece),"|%d",GUOBAOROU_FLASH_MS);
        if(append(out,cap,&used,piece)<0) return -1;
    } else if (s->type==GAME_CHINESE) {
        if(append(out,cap,&used,"CHINESE|")<0) return -1;
        for(int i=0;i<s->chinese.question_count;i++) {
            if(i && append(out,cap,&used,",")<0) return -1;
            if(append(out,cap,&used,s->chinese.chinese_words[i])<0) return -1;
        }
        if(append(out,cap,&used,"|")<0) return -1;
        for(int i=0;i<CHINESE_CANDIDATE_COUNT;i++) {
            if(i && append(out,cap,&used,",")<0) return -1;
            if(append(out,cap,&used,s->chinese.candidates[i])<0) return -1;
        }
    } else if (s->type==GAME_COMPLAINT) {
        if(append(out,cap,&used,"COMPLAINT|")<0 ||
           append(out,cap,&used,s->complaint.situation)<0) return -1;
        for(int i=0;i<COMPLAINT_CHOICE_COUNT;i++) {
            if(append(out,cap,&used,"|")<0 ||
               append(out,cap,&used,s->complaint.options[i])<0) return -1;
        }
    }
    return 0;
}
int game_manager_timed_out(const GameSession *s, struct timespec now)
{
    return s->running && reached(now,s->deadline);
}
int game_manager_tie_elapsed(const GameSession *s, struct timespec now)
{
    return s->running && s->has_winner && reached(now,plus_ms(s->first_finish,TIE_WINDOW_MS));
}
IngredientStatus game_manager_submit_ingredient(GameSession *s,int slot,const char *ingredient)
{
    if(!s || !s->running || (s->type!=GAME_MALATANG_KO && s->type!=GAME_MALATANG_EN) ||
       slot<0 || slot>=MAX_CLIENTS || !ingredient || s->finished[slot]) return INGREDIENT_INVALID;
    struct timespec now;
    if(clock_gettime(CLOCK_MONOTONIC,&now)<0 || game_manager_timed_out(s,now) || game_manager_tie_elapsed(s,now))
        return INGREDIENT_INVALID;
    IngredientStatus result=malatang_submit(&s->order,&s->progress[slot],ingredient);
    if(result==INGREDIENT_COMPLETE) {
        s->finished[slot]=1;
        s->submit_time[slot]=now;
        if(!s->has_winner) {s->has_winner=1;s->first_finish=now;}
    }
    return result;
}
// Return -1 for invalid/closed input, 0 wrong, 1 correct or accepted.
int game_manager_submit_answer(GameSession *s,int slot,const char *answer)
{
    if(!s || !s->running || !answer || slot<0 || slot>=MAX_CLIENTS || s->finished[slot]) return -1;
    struct timespec now;
    if(clock_gettime(CLOCK_MONOTONIC,&now)<0 || game_manager_timed_out(s,now) || game_manager_tie_elapsed(s,now)) return -1;
    if(s->type==GAME_GUOBAOROU) {
        if (before(now, s->answer_opens)) { errno=EAGAIN; return -1; }

        int ok=guobaorou_check(&s->guobaorou,answer);
        if(ok<0) return -1;
        if(ok) {
            s->finished[slot]=1;s->submit_time[slot]=now;
            if(!s->has_winner) {s->has_winner=1;s->first_finish=now;}
        }
        return ok;
    }
    if(s->type==GAME_CHINESE) {
        int chosen[CHINESE_QUESTION_COUNT];
        const char *p=answer;
        for(int i=0;i<CHINESE_QUESTION_COUNT;i++) {
            if(*p<'0'||*p>'0'+CHINESE_CANDIDATE_COUNT-1) return -1;
            chosen[i]=*p++-'0';
            if(i<CHINESE_QUESTION_COUNT-1) { if(*p++!=',') return -1; }
        }
        if(*p!='\0') return -1;
        int cnt=chinese_count_correct(&s->chinese,chosen,CHINESE_QUESTION_COUNT);
        if(cnt<0) return -1;
        s->finished[slot]=1; s->correct_count[slot]=cnt;s->submit_time[slot]=now;
        return 1;
    }
    if(s->type==GAME_COMPLAINT) {
        if(strlen(answer)!=1 || answer[0]<'0' || answer[0]>='0'+COMPLAINT_CHOICE_COUNT) return -1;
        if(s->complaint_first_slot>=0) return -1;
        int ok=complaint_is_correct(&s->complaint,answer[0]-'0');
        if(ok<0) return -1;
        s->complaint_first_slot=slot;s->complaint_correct=ok;
        s->finished[slot]=1;s->submit_time[slot]=now;
        s->has_winner=1;s->first_finish=now;
        return ok;
    }
    return -1;
}
int game_manager_winner(const GameSession *s,int slot)
{
    if(!s || slot<0 || slot>=MAX_CLIENTS) return 0;
    if(s->type==GAME_CHINESE) {
        int best=-1, chosen=-1;
        for(int i=0;i<MAX_CLIENTS;i++) if(s->finished[i]) {
            if(s->correct_count[i]>best ||
               (s->correct_count[i]==best && (chosen<0 || before(s->submit_time[i],s->submit_time[chosen])))) {
                best=s->correct_count[i];chosen=i;
            }
        }
        return chosen>=0 && slot==chosen;
    }
    if(s->type==GAME_COMPLAINT) return s->complaint_correct && slot==s->complaint_first_slot;
    return s->finished[slot];
}
