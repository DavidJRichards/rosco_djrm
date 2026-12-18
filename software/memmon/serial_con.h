#ifndef SERIAL_CON_H
#define SERIAL_CON_H

#include <stdbool.h>

/* Redirect EFP_PRINT, EFP_PRINTLN, and EFP_PRINTCHAR to DUART Channel A */
void serial_con_enable(void);

/* Restore original firmware EFP console vectors (Xosera VGA) */
void serial_con_restore(void);

/* Query whether serial console override is active */
bool serial_con_is_active(void);

#endif /* SERIAL_CON_H */
