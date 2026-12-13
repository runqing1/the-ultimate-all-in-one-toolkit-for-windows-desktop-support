#ifndef TOOLBOX_PROJECTOR_UI_H
#define TOOLBOX_PROJECTOR_UI_H

#include <windows.h>

int projector_ui_show(HINSTANCE instance, HWND parent);
int projector_ui_is_open(void);
int projector_ui_is_busy(void);

#endif
