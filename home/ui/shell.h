#pragma once
#include "ui.h"
/* Fixed player navigation and system overlays. */
extern const struct pclass home_page;
extern const int shell_icons[4];
void shell_footer_base(void);

void shell_draw(void),shell_tick(void),shell_init(void);
void shell_volume(void),shell_power(void),shell_usb(void);
int shell_key(int code,int down);
void shell_off(void),ui_off(void);
void settings_bt(void);
