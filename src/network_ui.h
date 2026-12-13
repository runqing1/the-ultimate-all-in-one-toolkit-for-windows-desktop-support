#ifndef TOOLBOX_NETWORK_UI_H
#define TOOLBOX_NETWORK_UI_H

#include <windows.h>

int network_ui_show(HINSTANCE instance, HWND parent);
int network_ui_is_busy(void);
int network_ui_is_open(void);

#endif
