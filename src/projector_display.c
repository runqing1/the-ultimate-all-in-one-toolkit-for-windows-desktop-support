#include "projector_display.h"

#include <setupapi.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wingdi.h>

#include "repair_log.h"

typedef struct DisplayEnumContext {
    PrjDisplayList *list;
    RepairContext *log;
} DisplayEnumContext;

static void copy_wide(wchar_t *dst, size_t cch, const wchar_t *src)
{
    if (cch == 0) return;
    if (src == NULL) src = L"";
    wcsncpy(dst, src, cch - 1);
    dst[cch - 1] = L'\0';
}

static int path_contains(const wchar_t *path, const wchar_t *fragment)
{
    if (path == NULL || fragment == NULL) return 0;
    while (*path) {
        const wchar_t *p = path;
        const wchar_t *f = fragment;
        while (*p && *f && towlower(*p) == towlower(*f)) {
            ++p;
            ++f;
        }
        if (*f == L'\0') return 1;
        ++path;
    }
    return 0;
}

static BOOL CALLBACK monitor_name_callback(HMONITOR monitor, HDC dc, RECT *rect,
                                            LPARAM parameter)
{
    DisplayEnumContext *context = (DisplayEnumContext *)parameter;
    MONITORINFOEXW info;
    int i;
    (void)dc;
    (void)rect;

    ZeroMemory(&info, sizeof(info));
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, (MONITORINFO *)&info)) return 1;
    for (i = 0; i < context->list->count; ++i) {
        PrjDisplay *display = &context->list->displays[i];
        if (_wcsicmp(display->device_name, info.szDevice) == 0) {
            display->monitor = monitor;
            display->primary = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;
            break;
        }
    }
    return 1;
}

static int read_edid_from_key(HKEY key, PrjDisplay *display)
{
    DWORD type = 0;
    DWORD size = 0;
    DWORD result;
    unsigned char *full = NULL;

    display->edid_size = 0;
    display->edid_total_size = 0;
    result = RegQueryValueExW(key, L"EDID", NULL, &type, NULL, &size);
    if (result != ERROR_SUCCESS || type != REG_BINARY || size < 128 ||
        size > 1024 * 1024) {
        display->edid_error = result == ERROR_SUCCESS ? ERROR_INVALID_DATA : result;
        return 0;
    }
    full = (unsigned char *)malloc(size);
    if (full == NULL) {
        display->edid_error = ERROR_NOT_ENOUGH_MEMORY;
        return 0;
    }
    result = RegQueryValueExW(key, L"EDID", NULL, &type, full, &size);
    if (result != ERROR_SUCCESS || type != REG_BINARY || size < 128) {
        display->edid_error = result == ERROR_SUCCESS ? ERROR_INVALID_DATA : result;
        free(full);
        return 0;
    }
    display->edid_total_size = size;
    display->edid_size = size < sizeof(display->edid) ? size
                                                       : sizeof(display->edid);
    memcpy(display->edid, full, display->edid_size);
    free(full);
    return 1;
}

static int read_edid_from_interface(PrjDisplay *display)
{
    HDEVINFO devices;
    SP_DEVICE_INTERFACE_DATA interface_data;
    SP_DEVINFO_DATA device_data;
    SP_DEVICE_INTERFACE_DETAIL_DATA_W *detail = NULL;
    HKEY key;
    DWORD required = 0;
    DWORD error = ERROR_INVALID_DATA;
    int read = 0;

    if (display->device_id[0] == L'\0') return 0;
    devices = SetupDiCreateDeviceInfoList(NULL, NULL);
    if (devices == INVALID_HANDLE_VALUE) {
        display->edid_error = GetLastError();
        return 0;
    }
    ZeroMemory(&interface_data, sizeof(interface_data));
    interface_data.cbSize = sizeof(interface_data);
    if (!SetupDiOpenDeviceInterfaceW(devices, display->device_id, 0,
                                     &interface_data)) {
        display->edid_error = GetLastError();
        SetupDiDestroyDeviceInfoList(devices);
        return 0;
    }
    ZeroMemory(&device_data, sizeof(device_data));
    device_data.cbSize = sizeof(device_data);
    if (!SetupDiGetDeviceInterfaceDetailW(devices, &interface_data, NULL, 0,
                                          &required, &device_data) &&
        GetLastError() != ERROR_INSUFFICIENT_BUFFER) {
        display->edid_error = GetLastError();
        SetupDiDestroyDeviceInfoList(devices);
        return 0;
    }
    if (required < sizeof(*detail) || required > 32768) {
        display->edid_error = ERROR_INVALID_DATA;
        SetupDiDestroyDeviceInfoList(devices);
        return 0;
    }
    detail = (SP_DEVICE_INTERFACE_DETAIL_DATA_W *)malloc(required);
    if (detail == NULL) {
        display->edid_error = ERROR_NOT_ENOUGH_MEMORY;
        SetupDiDestroyDeviceInfoList(devices);
        return 0;
    }
    detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
    if (!SetupDiGetDeviceInterfaceDetailW(devices, &interface_data, detail,
                                          required, NULL, &device_data)) {
        display->edid_error = GetLastError();
        free(detail);
        SetupDiDestroyDeviceInfoList(devices);
        return 0;
    }
    free(detail);

    /* EDID 通常在设备硬件键的 Device Parameters，而不是接口实例键。 */
    key = SetupDiOpenDevRegKey(devices, &device_data, DICS_FLAG_GLOBAL, 0,
                               DIREG_DEV, KEY_READ | KEY_WOW64_64KEY);
    if (key == INVALID_HANDLE_VALUE) {
        display->edid_error = GetLastError();
        SetupDiDestroyDeviceInfoList(devices);
        return 0;
    }
    if (read_edid_from_key(key, display)) {
        read = 1;
        error = 0;
    } else {
        HKEY params;
        error = display->edid_error;
        if (RegOpenKeyExW(key, L"Device Parameters", 0,
                          KEY_READ | KEY_WOW64_64KEY, &params) == ERROR_SUCCESS) {
            if (read_edid_from_key(params, display)) read = 1;
            else error = display->edid_error;
            RegCloseKey(params);
        }
    }
    RegCloseKey(key);
    SetupDiDestroyDeviceInfoList(devices);
    display->edid_error = error;
    return read;
}

static void read_monitor_edid(PrjDisplay *display, RepairContext *log)
{
    HKEY root;
    HKEY params;
    wchar_t subkey[PRJ_DEVICE_PATH_CCH];
    LONG status = ERROR_INVALID_DATA;

    /* EDD_GET_DEVICE_INTERFACE_NAME 返回监视器设备接口路径，优先经 SetupAPI 打开。 */
    if (read_edid_from_interface(display)) goto parsed;

    /* 兼容返回 DISPLAY\... 实例路径的系统：直接打开 Enum 下的设备参数。 */
    if (_wcsnicmp(display->device_id, L"DISPLAY\\", 8) == 0) {
        _snwprintf(subkey, sizeof(subkey) / sizeof(subkey[0]),
                   L"SYSTEM\\CurrentControlSet\\Enum\\%s", display->device_id);
        status = RegOpenKeyExW(HKEY_LOCAL_MACHINE, subkey, 0,
                               KEY_READ | KEY_WOW64_64KEY, &root);
        if (status == ERROR_SUCCESS) {
            status = RegOpenKeyExW(root, L"Device Parameters", 0,
                                   KEY_READ | KEY_WOW64_64KEY, &params);
            if (status == ERROR_SUCCESS) {
                (void)read_edid_from_key(params, display);
                RegCloseKey(params);
            }
            RegCloseKey(root);
        }
        if (display->edid_size < 128 && status != ERROR_SUCCESS)
            display->edid_error = (DWORD)status;
    }

parsed:
    if (display->edid_size >= 128) {
        prj_edid_parse(display->edid, display->edid_size, &display->edid_info);
        repair_log(log, L"EDID %s: size=%u valid=%d key=%ls error=%lu",
                   display->device_name, (unsigned)display->edid_size,
                   display->edid_info.valid, display->edid_info.device_key,
                   display->edid_error);
    } else {
        repair_log(log, L"EDID %s unavailable: Win32=%lu",
                   display->device_name, display->edid_error);
    }
}

static void apply_display_topology(PrjDisplayList *list)
{
    UINT32 path_count = 0;
    UINT32 mode_count = 0;
    DISPLAYCONFIG_PATH_INFO *paths = NULL;
    DISPLAYCONFIG_MODE_INFO *modes = NULL;
    LONG result;
    UINT32 i;

    result = GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS,
                                         &path_count, &mode_count);
    if (result != ERROR_SUCCESS || path_count == 0) return;
    paths = (DISPLAYCONFIG_PATH_INFO *)calloc(path_count, sizeof(*paths));
    modes = (DISPLAYCONFIG_MODE_INFO *)calloc(mode_count, sizeof(*modes));
    if (paths == NULL || modes == NULL) {
        free(paths);
        free(modes);
        return;
    }
    result = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &path_count, paths,
                                &mode_count, modes, NULL);
    if (result == ERROR_SUCCESS) {
        for (i = 0; i < path_count; ++i) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME source;
            DISPLAYCONFIG_TARGET_DEVICE_NAME target;
            UINT32 j;
            ZeroMemory(&source, sizeof(source));
            source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
            source.header.size = sizeof(source);
            source.header.adapterId = paths[i].sourceInfo.adapterId;
            source.header.id = paths[i].sourceInfo.id;
            if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS)
                continue;
            for (j = 0; j < (UINT32)list->count; ++j) {
                PrjDisplay *d = &list->displays[j];
                if (_wcsicmp(d->device_name, source.viewGdiDeviceName) != 0)
                    continue;
                if (paths[i].targetInfo.outputTechnology ==
                    DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL) {
                    d->likely_internal = 1;
                    d->external_candidate = 0;
                }
                ZeroMemory(&target, sizeof(target));
                target.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
                target.header.size = sizeof(target);
                target.header.adapterId = paths[i].targetInfo.adapterId;
                target.header.id = paths[i].targetInfo.id;
                if (DisplayConfigGetDeviceInfo(&target.header) == ERROR_SUCCESS &&
                    target.monitorDevicePath[0] != L'\0')
                    copy_wide(d->device_id, PRJ_DEVICE_PATH_CCH,
                              target.monitorDevicePath);
            }
        }
    }
    free(paths);
    free(modes);
    list->external_count = 0;
    for (i = 0; i < (UINT32)list->count; ++i) {
        if (list->displays[i].external_candidate) ++list->external_count;
    }
}

static void read_display_mode(PrjDisplay *display, RepairContext *log)
{
    DEVMODEW mode;
    ZeroMemory(&mode, sizeof(mode));
    mode.dmSize = sizeof(mode);
    if (!EnumDisplaySettingsW(display->device_name, ENUM_CURRENT_SETTINGS, &mode)) {
        display->mode_error = GetLastError();
        return;
    }
    display->width = (int)mode.dmPelsWidth;
    display->height = (int)mode.dmPelsHeight;
    display->refresh = (int)mode.dmDisplayFrequency;
    display->bits_per_pixel = (int)mode.dmBitsPerPel;
    repair_log(log, L"Display mode %s: %dx%d@%d %dbpp",
               display->device_name, display->width, display->height,
               display->refresh, display->bits_per_pixel);
}

static void read_color_state(PrjDisplay *display, RepairContext *log)
{
    HDC dc;
    DWORD length;
    WORD ramp[3][256];
    int channel;
    int i;

    dc = CreateDCW(display->device_name, NULL, NULL, NULL);
    if (dc == NULL) {
        display->icc_state = PRJ_STATE_FAILED;
        display->icc_error = GetLastError();
        return;
    }

    length = display->icc_path[0] ? PRJ_PROFILE_CCH : PRJ_PROFILE_CCH;
    if (GetICMProfileW(dc, &length, display->icc_path)) {
        HANDLE file = CreateFileW(display->icc_path, GENERIC_READ,
                                  FILE_SHARE_READ, NULL, OPEN_EXISTING,
                                  FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE) {
            display->icc_openable = 1;
            CloseHandle(file);
            display->icc_state = PRJ_STATE_NORMAL;
        } else {
            display->icc_state = PRJ_STATE_WARNING;
            display->icc_error = GetLastError();
        }
    } else {
        DWORD error = GetLastError();
        display->icc_error = error;
        display->icc_state = error == ERROR_NOT_SUPPORTED
                                 ? PRJ_STATE_UNSUPPORTED : PRJ_STATE_WARNING;
    }

    ZeroMemory(ramp, sizeof(ramp));
    if (GetDeviceGammaRamp(dc, ramp)) {
        unsigned int maximum = 0;
        int suspicious_channels = 0;
        display->gamma_read = 1;
        for (channel = 0; channel < 3; ++channel) {
            unsigned int channel_max = 0;
            int previous_delta = 0;
            int reversals = 0;
            for (i = 1; i < 256; ++i) {
                unsigned int expected = (unsigned int)((i * 65535 + 127) / 255);
                unsigned int actual = ramp[channel][i];
                unsigned int deviation = actual > expected ? actual - expected
                                                           : expected - actual;
                int delta = (int)ramp[channel][i] - (int)ramp[channel][i - 1];
                if (deviation > channel_max) channel_max = deviation;
                if (i > 1 && previous_delta > 0 && delta < 0) ++reversals;
                previous_delta = delta;
            }
            if (channel_max > maximum) maximum = channel_max;
            if (channel_max > 12000 || reversals >= 4) ++suspicious_channels;
        }
        display->gamma_max_deviation = maximum;
        display->gamma_suspicious = suspicious_channels > 0;
    }
    DeleteDC(dc);
    repair_log(log, L"Color %s: state=%d icc_error=%lu openable=%d gamma=%d suspicious=%d maxdev=%u",
               display->device_name, display->icc_state, display->icc_error,
               display->icc_openable, display->gamma_read,
               display->gamma_suspicious, display->gamma_max_deviation);
}

void projector_display_collect(PrjDisplayList *list, RepairContext *log)
{
    DISPLAY_DEVICEW adapter;
    int adapter_index;
    DisplayEnumContext context;

    if (list == NULL) return;
    ZeroMemory(list, sizeof(*list));
    context.list = list;
    context.log = log;

    ZeroMemory(&adapter, sizeof(adapter));
    adapter.cb = sizeof(adapter);
    for (adapter_index = 0;
         EnumDisplayDevicesW(NULL, adapter_index, &adapter, 0);
         ++adapter_index) {
        DISPLAY_DEVICEW monitor;
        int monitor_index;
        if (!(adapter.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)) continue;
        ZeroMemory(&monitor, sizeof(monitor));
        monitor.cb = sizeof(monitor);
        for (monitor_index = 0;
             EnumDisplayDevicesW(adapter.DeviceName, monitor_index, &monitor,
                                 EDD_GET_DEVICE_INTERFACE_NAME);
             ++monitor_index) {
            PrjDisplay *display;
            if (list->count >= PRJ_MAX_DISPLAYS) break;
            if (!(monitor.StateFlags & DISPLAY_DEVICE_ACTIVE) &&
                !(monitor.StateFlags & DISPLAY_DEVICE_ATTACHED)) continue;
            display = &list->displays[list->count++];
            copy_wide(display->adapter_name, 128, adapter.DeviceName);
            copy_wide(display->device_name, 128, adapter.DeviceName);
            copy_wide(display->device_string, 128, monitor.DeviceString);
            copy_wide(display->device_id, PRJ_DEVICE_PATH_CCH, monitor.DeviceID);
            copy_wide(display->device_key_path, PRJ_DEVICE_PATH_CCH,
                      monitor.DeviceKey);
            display->active = (monitor.StateFlags & DISPLAY_DEVICE_ACTIVE) != 0;
            display->likely_internal =
                path_contains(monitor.DeviceID, L"\\PNP09") ||
                path_contains(monitor.DeviceString, L"内置") ||
                path_contains(monitor.DeviceString, L"Internal");
            display->external_candidate = display->active &&
                                           !display->likely_internal;
            if (display->external_candidate) ++list->external_count;
            read_display_mode(display, log);
            read_monitor_edid(display, log);
            read_color_state(display, log);
        }
    }

    EnumDisplayMonitors(NULL, NULL, monitor_name_callback, (LPARAM)&context);
    apply_display_topology(list);
    repair_log(log, L"Display enumeration complete: %d display(s), %d external candidate(s)",
               list->count, list->external_count);
}

const PrjDisplay *projector_display_matched(const PrjDisplayList *list,
                                             const PrjConfig *config,
                                             int *device_index,
                                             PrjMatch *match)
{
    int i;
    int matched_display = -1;
    int matched_profile = -1;
    int matches = 0;
    int ambiguous = 0;
    int unregistered = 0;
    PrjMatch result;

    if (device_index != NULL) *device_index = -1;
    if (match != NULL) *match = PRJ_MATCH_IDENTITY;
    if (list == NULL || config == NULL) return NULL;

    for (i = 0; i < list->count; ++i) {
        int profile = -1;
        PrjMatch current;
        const PrjDisplay *d = &list->displays[i];
        if (!d->external_candidate) continue;
        current = prj_match_device(config, &d->edid_info, &profile);
        if (current == PRJ_MATCH_UNIQUE) {
            ++matches;
            matched_display = i;
            matched_profile = profile;
        } else if (current == PRJ_MATCH_AMBIGUOUS) {
            ++ambiguous;
        } else if (current == PRJ_MATCH_NONE) {
            ++unregistered;
        }
    }
    result = prj_match_resolve(matches, ambiguous, unregistered);
    if (match != NULL) *match = result;
    if (result != PRJ_MATCH_UNIQUE || matches != 1) return NULL;
    if (device_index != NULL) *device_index = matched_profile;
    return &list->displays[matched_display];
}

int projector_display_refresh_identity(PrjDisplay *display)
{
    if (display == NULL) return 0;
    display->edid_info.device_key[0] = L'\0';
    if (display->edid_size < 128) return 0;
    return prj_edid_parse(display->edid, display->edid_size,
                          &display->edid_info);
}

void projector_open_color_management(HWND parent)
{
    SHELLEXECUTEINFOW info;
    ZeroMemory(&info, sizeof(info));
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS;
    info.hwnd = parent;
    info.lpVerb = L"open";
    info.lpFile = L"colorcpl.exe";
    info.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&info)) {
        MessageBoxW(parent,
                    L"无法自动打开 Windows 颜色管理。请打开控制面板，搜索并进入“颜色管理”。",
                    L"投影仪诊断", MB_OK | MB_ICONINFORMATION);
    } else if (info.hProcess != NULL) {
        CloseHandle(info.hProcess);
    }
}
