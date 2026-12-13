/* files.h - the games' files (files.c), found in any letter case as DOS programs expect, and the
 * files a game has open by DOS handle. */
#ifndef ENG_FILES_H
#define ENG_FILES_H
#include <stddef.h>
#include <stdio.h>

/* the path of DOS name dosname (drive and path dropped, any case) in folder dir; 1 if found */
int eng_file_find(const char *dir, const char *dosname, char *path, size_t n);

/* the game's open files, by DOS handle (5 on; 0-2 are the console) */
#define ENG_FILES 32
void eng_files_dir(const char *dir);    /* where the game's files are */
int eng_files_open(const char *dosname, const char *mode);    /* its handle, or -1: not there */
FILE *eng_files_get(int handle);        /* NULL: not open */
void eng_files_close(int handle);
/* every handle's position (-1: not open), for snapshots (engine/image.c) */
void eng_files_tell(long pos[ENG_FILES]);
void eng_files_seek(const long pos[ENG_FILES]);
/* for save states: the name and mode a handle was opened with (NULL: not open), close all,
   reopen as a given handle */
const char *eng_files_name(int handle, const char **mode);
void eng_files_close_all(void);
int eng_files_reopen(int handle, const char *dosname, const char *mode);
#endif
