/* osfile.c - files and folders the same way on every system (osfile.h) */
#include "osfile.h"
#include <string.h>
#include <ctype.h>
#include <sys/stat.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <wchar.h>
#else
#include <dirent.h>
#endif

#ifdef _WIN32
/* UTF-8 to the wide characters Windows' own calls take; 0 if it does not fit */
static int wide(const char *s, wchar_t *w, int n)
{
    return MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n) > 0;
}

int eng_wide(const char *path, wchar_t *w, int n) { return wide(path, w, n); }
#endif

FILE *eng_fopen(const char *path, const char *mode)
{
#ifdef _WIN32
    wchar_t wp[1024], wm[16];
    if (wide(path, wp, 1024) && wide(mode, wm, 16)) return _wfopen(wp, wm);
#endif
    return fopen(path, mode);
}

int eng_file_exists(const char *path)
{
    FILE *f = eng_fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}

int eng_dir_exists(const char *path)
{
#ifdef _WIN32
    wchar_t wp[1024];
    if (wide(path, wp, 1024)) {
        DWORD a = GetFileAttributesW(wp);
        return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
    }
#endif
    struct stat st;
    return stat(path, &st) == 0 && (st.st_mode & S_IFDIR);
}

int eng_mkdir(const char *path)
{
    if (eng_dir_exists(path)) return 1;
#ifdef _WIN32
    wchar_t wp[1024];
    if (wide(path, wp, 1024)) return _wmkdir(wp) == 0;
    return _mkdir(path) == 0;
#else
    return mkdir(path, 0755) == 0;
#endif
}

void eng_path_dir(const char *path, char *out, size_t n)
{
    const char *a = strrchr(path, '/'), *b = strrchr(path, '\\');
    if (!a || (b && b > a)) a = b;
    if (!a) { if (n) out[0] = 0; return; }
    size_t len = (size_t)(a - path);
    if (len == 0) len = 1;                      /* "/x": the root */
    if (len >= n) len = n - 1;
    memcpy(out, path, len);
    out[len] = 0;
}

int eng_path_absolute(const char *path)
{
    return path[0] == '/' || path[0] == '\\' || (path[0] && path[1] == ':');
}

int eng_path_find(const char *parent, const char *name, char *out, size_t n)
{
    const char *sep = parent[0] && !strchr("/\\", parent[strlen(parent) - 1]) ? "/" : "";
    snprintf(out, n, "%s%s%s", parent, sep, name);
    if (eng_dir_exists(out) || eng_file_exists(out)) return 1;
#ifndef _WIN32
    DIR *d = opendir(parent[0] ? parent : ".");
    if (!d) return 0;
    struct dirent *e;
    int found = 0;
    while ((e = readdir(d)) != NULL) {
        const char *x = e->d_name, *y = name;
        while (*x && *y && tolower((unsigned char)*x) == tolower((unsigned char)*y)) x++, y++;
        if (!*x && !*y) { snprintf(out, n, "%s%s%s", parent, sep, e->d_name); found = 1; break; }
    }
    closedir(d);
    return found;
#else
    return 0;                                   /* Windows: names are not case sensitive */
#endif
}
