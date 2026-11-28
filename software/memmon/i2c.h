#ifndef I2C_H
#define I2C_H

#include <stdbool.h>

bool check_exp_board(void);
void cmd_pldtest(void);
void cmd_i2cscan(void);
void cmd_i2cr(char *args);
void cmd_i2cw(char *args);
void cmd_rtc(char *args);
void cmd_ee24(char *args);
void cmd_temp(void);
void cmd_owid(void);

#endif
