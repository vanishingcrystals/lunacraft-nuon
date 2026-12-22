#ifndef UI_H
#define UI_H
#include "game.h"
enum { ACT_NONE, ACT_LAUNCH, ACT_RESUME, ACT_QUIT, ACT_BACK };
extern int ui_moon;
void ui_open_title(void);
int ui_title(fix dt); /* handles and draws the menus; returns an ACT_ */
void ui_loading(int percent);
void ui_hud(int bag);
void ui_open_pause(void);
int ui_pause(void);
void ui_open_inventory(void);
int ui_inventory(void); /* ACT_BACK when closed */
int ui_death(void);
#endif
