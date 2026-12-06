/* files.c - the games' files in any letter case (files.h) */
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
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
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
