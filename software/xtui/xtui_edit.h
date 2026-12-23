#ifndef XTUI_EDIT_H
#define XTUI_EDIT_H

#include <stdbool.h>
#include <stdint.h>

#define XTUI_EDIT_MAX_BYTES 16384

/* Optional fallback reader when fl_fopen cannot open a path directly */
typedef uint32_t (*xtui_cluster_read_fn)(uint32_t cluster, uint32_t file_size, uint8_t *dst, uint32_t max_bytes);

/* Opens a full-screen 16 KB text editor on full_path. Returns true if saved. */
bool xtui_edit_file(const char *full_path, uint32_t file_size, uint32_t cluster, xtui_cluster_read_fn fallback_read);

#endif /* XTUI_EDIT_H */
