#ifndef XEDIT_CORE_H
#define XEDIT_CORE_H

#include <stdbool.h>
#include <stdint.h>

#define XEDIT_MAX_BYTES 32768

/* Full-screen ANSI/Xosera general text editor; returns true if saved */
bool xedit_text_file(const char *path, int cols, int rows);

#endif /* XEDIT_CORE_H */
