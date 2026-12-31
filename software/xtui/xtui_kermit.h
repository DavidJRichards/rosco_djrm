#ifndef XTUI_KERMIT_H
#define XTUI_KERMIT_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char     name[96];
    uint32_t size;
    bool     is_dir;
} xtui_remote_entry_t;

typedef enum {
    XTUI_KERMIT_XPORT_SERIAL = 0,
    XTUI_KERMIT_XPORT_TCP    = 1
} xtui_kermit_xport_t;

/* Select Serial (DUART A) or TCP (W5500 Socket 0) transport */
void xtui_kermit_set_transport(xtui_kermit_xport_t mode);
xtui_kermit_xport_t xtui_kermit_get_transport(void);

/* Initialize W5500 LAN (192.168.178.226) and connect TCP Socket 0 to host_ip:port (e.g. "192.168.178.20:1649") */
bool xtui_kermit_tcp_connect(const char *host_port);

/* Disconnect and close TCP Socket 0 */
void xtui_kermit_tcp_close(void);

/* Receive a file via E-Kermit over DUART Channel A directly into target_dir. */
bool xtui_kermit_get(const char *target_dir);

/* Send full_path (with filename short_name) via E-Kermit over DUART Channel A. */
bool xtui_kermit_send(const char *full_path, const char *short_name, uint32_t cluster, uint32_t file_size);

/* Change remote directory on C-Kermit server (pass "." to query current dir)
 * and optionally capture the resulting working directory path in out_cwd. */
bool xtui_kermit_remote_cwd(const char *subdir, char *out_cwd, int max_cwd);

/* Query remote directory listing from C-Kermit server into entries[] */
int xtui_kermit_remote_dir(xtui_remote_entry_t *entries, int max_entries);

/* Request remote_name from C-Kermit server ('R' packet) and save into target_dir */
bool xtui_kermit_remote_get(const char *remote_name, const char *target_dir);

/* Delete remote file on C-Kermit server ('G' + 'E') */
bool xtui_kermit_remote_del(const char *remote_name);

/* Send 'F' (Finish) packet to exit C-Kermit server mode cleanly */
void xtui_kermit_remote_finish(void);

/* Query current working directory on C-Kermit server ('G' + 'P') */
bool xtui_kermit_remote_pwd(char *out_cwd, int max_cwd);

/* Stream remote text file ('G' + 'T') into dst_buf; returns bytes decoded or -1 on error */
int xtui_kermit_remote_type(const char *remote_name, uint8_t *dst_buf, uint32_t max_bytes);

/* Request C-Kermit server to spool remote_name to host printer ('C' + "lpr <file>") */
bool xtui_kermit_remote_print(const char *remote_name);

#endif /* XTUI_KERMIT_H */
