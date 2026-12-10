/* files.c - the games' files in any letter case (files.h) */
#include "osfile.h"
#include "files.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <dirent.h>
#endif

int eng_file_find(const char *dir, const char *dosname, char *path, size_t n)
{
    char want[128]; int k = 0;
    for (const char *s = dosname; *s && k < 127; s++) {
        char c = *s;
        if (c == '\\' || c == '/' || c == ':') { k = 0; continue; }
        want[k++] = (char)toupper((unsigned char)c);
    }
    want[k] = 0;
#ifdef _WIN32
    /* file names are not case sensitive here: it is there or not */
    snprintf(path, n, "%s/%s", dir, want);
    return eng_file_exists(path);
#else
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *e;
    int found = 0;
    while ((e = readdir(d))) {
        char up[256]; int i;
        for (i = 0; e->d_name[i] && i < 255; i++) up[i] = (char)toupper((unsigned char)e->d_name[i]);
        up[i] = 0;
        if (!strcmp(up, want)) { snprintf(path, n, "%s/%s", dir, e->d_name); found = 1; break; }
    }
    closedir(d);
    return found;
#endif
}

/* ---------------- the open files ---------------- */
static char files_dir[1024];
static FILE *files[ENG_FILES];
static char files_name[ENG_FILES][64], files_mode[ENG_FILES][4];    /* as opened (snapshots) */

void eng_files_dir(const char *dir) { snprintf(files_dir, sizeof files_dir, "%s", dir); }

int eng_files_open(const char *dosname, const char *mode)
{
    char path[1200];
    int i;
    if (!eng_file_find(files_dir, dosname, path, sizeof path)) return -1;
    FILE *f = eng_fopen(path, mode);
    if (!f) return -1;
    for (i = 5; i < ENG_FILES && files[i]; i++) ;
    if (i == ENG_FILES) { fclose(f); return -1; }   /* all in use: not a slot taken over */
    files[i] = f;
    snprintf(files_name[i], sizeof files_name[i], "%s", dosname);
    snprintf(files_mode[i], sizeof files_mode[i], "%s", mode);
    return i;
}

const char *eng_files_name(int h, const char **mode)
{
    if (h < 0 || h >= ENG_FILES || !files[h]) return NULL;
    if (mode) *mode = files_mode[h];
    return files_name[h];
}

void eng_files_close_all(void)
{
    for (int i = 0; i < ENG_FILES; i++) eng_files_close(i);
}

int eng_files_reopen(int h, const char *dosname, const char *mode)
{
    char path[1200];
    if (h < 0 || h >= ENG_FILES || !eng_file_find(files_dir, dosname, path, sizeof path)) return 0;
    eng_files_close(h);
    if (!(files[h] = eng_fopen(path, mode))) return 0;
    snprintf(files_name[h], sizeof files_name[h], "%s", dosname);
    snprintf(files_mode[h], sizeof files_mode[h], "%s", mode);
    return 1;
}

FILE *eng_files_get(int h) { return h >= 0 && h < ENG_FILES ? files[h] : NULL; }
void eng_files_close(int h) { if (h >= 0 && h < ENG_FILES && files[h]) { fclose(files[h]); files[h] = NULL; } }

void eng_files_tell(long pos[ENG_FILES])
{
    for (int i = 0; i < ENG_FILES; i++) pos[i] = files[i] ? ftell(files[i]) : -1;
}

void eng_files_seek(const long pos[ENG_FILES])
{
    for (int i = 0; i < ENG_FILES; i++) if (files[i] && pos[i] >= 0) fseek(files[i], pos[i], SEEK_SET);
}
