#ifndef XTUI_KERMIT_H
#define XTUI_KERMIT_H

#include <stdbool.h>
#include <stdint.h>

/* Receive a file via E-Kermit over DUART Channel A directly into target_dir.
 * Returns true if a file was received and saved. */
bool xtui_kermit_get(const char *target_dir);

/* Send full_path (with filename short_name) via E-Kermit over DUART Channel A.
 * Returns true if transfer completed cleanly. */
bool xtui_kermit_send(const char *full_path, const char *short_name, uint32_t cluster, uint32_t file_size);

#endif /* XTUI_KERMIT_H */
