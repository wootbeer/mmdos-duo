/* context.c - an EngContext as [music] keys, most particular first. Each key comes as
 * "<game>.<key>" and then "<key>" alone, so one mapping can serve both games.
 *
 *   stage:  stage.<name>[.<part>], stage.<master>, stage.<number>, stage   e.g. mm3.stage.sewer,
 *           mm3.stage.blademan
 *   boss:   stage.<name>.boss, stage.<number>.boss, boss, then the stage's keys
 *   Wily:   stage.wily.<part>, stage.wily (and .boss as above)
 *   others: setup, title, stage_select, wily_intro, stage_clear, death, weapon_get,
 *           weapon_menu, pause, game_over, ending
 * Unmapped, weapon_menu and pause keep what plays; the others are silent. */
#include "context.h"
#include <stdio.h>
#include <string.h>

const char *const eng_ctx_names[ENG_CTX_COUNT] = {
    "none", "setup", "title", "stage_select", "wily_intro", "stage", "stage_clear", "death",
    "weapon_get", "weapon_menu", "pause", "game_over", "ending",
};

int eng_context_keys(const char *game, const EngContext *c, char keys[][64], const char **list)
{
    char base[10][48];
    int nb = 0, n = 0;
    int screen = c->screen >= 0 && c->screen < ENG_CTX_COUNT ? c->screen : ENG_CTX_NONE;
    if (screen == ENG_CTX_STAGE && c->stage) {
        char names[4][32];
        int nn = 0;
        if (c->part) snprintf(names[nn++], 32, "%.16s.%d", c->stage, c->part);
        snprintf(names[nn++], 32, "%.24s", c->stage);
        if (c->master) snprintf(names[nn++], 32, "%.24s", c->master);
        if (c->stage_no) snprintf(names[nn++], 32, "%d", c->stage_no);
        if (c->boss) {
            for (int i = 0; i < nn; i++) snprintf(base[nb++], 48, "stage.%.31s.boss", names[i]);
            snprintf(base[nb++], 48, "boss");
        }
        for (int i = 0; i < nn; i++) snprintf(base[nb++], 48, "stage.%.31s", names[i]);
        snprintf(base[nb++], 48, "stage");
    } else if (screen != ENG_CTX_NONE) {
        snprintf(base[nb++], 48, "%.40s", eng_ctx_names[screen]);
    }
    for (int i = 0; i < nb && n + 2 < ENG_CTX_KEYS_MAX; i++) {
        snprintf(keys[n], 64, "%.15s.%.47s", game, base[i]);
        list[n] = keys[n]; n++;
        snprintf(keys[n], 64, "%.47s", base[i]);
        list[n] = keys[n]; n++;
    }
    if (screen == ENG_CTX_WEAPON_MENU || screen == ENG_CTX_PAUSE) list[n++] = "keep";
    list[n] = NULL;
    return n;
}

void eng_context_describe(const EngContext *c, char *out, int n)
{
    int screen = c->screen >= 0 && c->screen < ENG_CTX_COUNT ? c->screen : ENG_CTX_NONE;
    if (screen == ENG_CTX_STAGE)
        snprintf(out, (size_t)n, "stage %s%s%.0d%s", c->stage ? c->stage : "?", c->part ? " part " : "", c->part, c->boss ? " boss" : "");
    else snprintf(out, (size_t)n, "%s", eng_ctx_names[screen]);
}
