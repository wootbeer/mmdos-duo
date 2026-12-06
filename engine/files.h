/* files.h - the games' files (engine/files.c): found in a folder whatever the letter case the
 * file system gives them, as DOS programs expect. The emulated DOS (rig/pc.c) opens the files a
 * game asks for through it, and the platform finds the games' EXEs with it. */
#ifndef ENG_FILES_H
#define ENG_FILES_H
#include <stddef.h>

/* the path of the file named dosname (a DOS name: any path and drive before it are dropped,
   any case) in folder dir. 1 if it is there */
int eng_file_find(const char *dir, const char *dosname, char *path, size_t n);
#endif
