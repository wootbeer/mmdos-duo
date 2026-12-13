/* osfile.h - files and folders the same way on every system (osfile.c). Paths are UTF-8 (also on
 * Windows, whose fopen takes the code page). Names are matched in any letter case where the file
 * system cares, and both '/' and '\' separate folders. */
#ifndef ENGINE_OSFILE_H
#define ENGINE_OSFILE_H
#include <stdio.h>
#include <stddef.h>

FILE *eng_fopen(const char *path, const char *mode);
int eng_file_exists(const char *path);
int eng_dir_exists(const char *path);
int eng_mkdir(const char *path);                /* 1 made or already there */
/* the folder part of path into out (no separator at the end; "" if there is none) */
void eng_path_dir(const char *path, char *out, size_t n);
/* 1 if path starts at a root ("/x", "\x", "C:...") */
int eng_path_absolute(const char *path);
/* parent/name with name in any letter case: 1 if it is there, its path in out */
int eng_path_find(const char *parent, const char *name, char *out, size_t n);
#ifdef _WIN32
#include <wchar.h>
/* the path as UTF-16, for libraries that open files themselves; 1 if it fits */
int eng_wide(const char *path, wchar_t *w, int n);
#endif

#endif
