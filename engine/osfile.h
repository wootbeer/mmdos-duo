/* osfile.h - files and folders the same way on every system (osfile.c).
 *
 * Paths are UTF-8 everywhere (SDL gives them so). Windows' fopen, stat and mkdir take the
 * system's code page instead, so a folder with letters outside it (a user name with letters outside it) could not
 * be opened: these take UTF-8 there too. Folder names are matched in any letter case where the
 * file system cares (Linux, Android), as the games' own files are (files.c), and both '/' and
 * '\' separate folders. */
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
/* parent/name, with name matched in any letter case if the file system cares: 1 if that
   folder (or file) is there, its path in out */
int eng_path_find(const char *parent, const char *name, char *out, size_t n);
#ifdef _WIN32
#include <wchar.h>
/* the path in the wide characters Windows' own calls take (for libraries that open files
   themselves): 1 if it fits */
int eng_wide(const char *path, wchar_t *w, int n);
#endif

#endif
