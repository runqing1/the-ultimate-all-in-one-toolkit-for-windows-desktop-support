#ifndef TOOLBOX_PROJECTOR_DISPLAY_H
#define TOOLBOX_PROJECTOR_DISPLAY_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "projector_policy.h"
#include "repair.h"

#define PRJ_MAX_DISPLAYS 8
#define PRJ_DEVICE_PATH_CCH 256
#define PRJ_PROFILE_CCH 1024

typedef struct PrjDisplay {
    wchar_t adapter_name[128];
    wchar_t device_name[128];
    wchar_t device_string[128];
    wchar_t device_id[PRJ_DEVICE_PATH_CCH];
    wchar_t device_key_path[PRJ_DEVICE_PATH_CCH];
    HMONITOR monitor;
    int active;
    int primary;
    int likely_internal;
    int external_candidate;
    int width;
    int height;
    int refresh;
    int bits_per_pixel;
    DWORD mode_error;
    unsigned char edid[PRJ_EDID_BYTES];
    size_t edid_size;
    size_t edid_total_size;
    DWORD edid_error;
    PrjEdidInfo edid_info;
    wchar_t icc_path[PRJ_PROFILE_CCH];
    PrjState icc_state;
    DWORD icc_error;
    int icc_openable;
    int gamma_read;
    int gamma_suspicious;
    unsigned int gamma_max_deviation;
} PrjDisplay;

typedef struct PrjDisplayList {
    PrjDisplay displays[PRJ_MAX_DISPLAYS];
    int count;
    int external_count;
    int query_failed;
} PrjDisplayList;

void projector_display_collect(PrjDisplayList *list, RepairContext *log);
const PrjDisplay *projector_display_matched(const PrjDisplayList *list,
                                             const PrjConfig *config,
                                             int *device_index,
                                             PrjMatch *match);
int projector_display_refresh_identity(PrjDisplay *display);
void projector_open_color_management(HWND parent);

#endif
