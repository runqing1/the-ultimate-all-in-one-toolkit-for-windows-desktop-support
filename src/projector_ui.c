#include "projector_pjlink.h"
#include "projector_ui.h"

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <stdio.h>

#include "projector_config.h"
#include "projector_report.h"
#include "projector_testpattern.h"
#include "repair_log.h"

#define PRJ_UI_CLASS L"ITDesktopProjectorDiagnosticWindow"
#define PRJ_UI_TITLE L"投影仪诊断 - 桌面运维工具箱"

#define ID_PRJ_DIAGNOSE 4201
#define ID_PRJ_ROOM 4202
#define ID_PRJ_QUERY_ROOM 4203
#define ID_PRJ_PATTERN 4204
#define ID_PRJ_INPUT 4205
#define ID_PRJ_SWITCH_INPUT 4206
#define ID_PRJ_LEVEL 4207
#define ID_PRJ_LEVEL_KIND 4216
#define ID_PRJ_APPLY_LEVEL 4208
#define ID_PRJ_RESTORE 4209
#define ID_PRJ_COLOR 4210
#define ID_PRJ_COPY 4211
#define ID_PRJ_SAVE 4212
#define ID_PRJ_CLOSE 4213
#define ID_PRJ_RESULT 4214
#define ID_PRJ_PROGRESS 4215

#define WM_PRJ_PROGRESS (WM_APP + 30)
#define WM_PRJ_DONE (WM_APP + 31)

typedef struct PrjOriginal {
    int valid;
    int brightness_valid;
    int contrast_valid;
    int brightness;
    int contrast;
    int input;
    int profile;
    unsigned long generation;
    wchar_t device_path[PRJ_DEVICE_PATH_CCH];
} PrjOriginal;

typedef struct PrjWindow {
    HWND hwnd;
    HWND parent;
    HWND result;
    HWND status;
    HWND progress;
    HWND room_combo;
    HWND input_combo;
    HWND level_edit;
    HWND level_kind;
    HWND buttons[12];
    HFONT font;
    HFONT title_font;
    HBRUSH brush;
    RepairContext context;
    PrjConfig config;
    PrjDiagnosis diagnosis;
    PrjOriginal original;
    HANDLE worker;
    int running;
    int task;
    int write_contrast;
    int pending_code;
    UINT pending_level;
    int pending_profile;
    unsigned long generation;
    wchar_t pending_room[PRJ_ROOM_CCH];
    wchar_t write_device_path[PRJ_DEVICE_PATH_CCH];
} PrjWindow;

static PrjWindow prj;

static void set_status(const wchar_t *text)
{
    if (prj.status) SetWindowTextW(prj.status, text);
}

static int revalidate_for_write(int expected_profile, wchar_t *path,
                                size_t path_cch);
static void clear_original(void);

static void progress_callback(const wchar_t *message, void *data)
{
    HWND hwnd = (HWND)data;
    if (IsWindow(hwnd))
        SendMessageW(hwnd, WM_PRJ_PROGRESS, 0, (LPARAM)message);
}

static void refresh_controls(void)
{
    int writable = prj.diagnosis.match == PRJ_MATCH_UNIQUE &&
                   !prj.diagnosis.manual_room && !prj.running;
    int pjl_inputs = writable && prj.diagnosis.pjl.input_count > 0;
    int brightness = writable && prj.diagnosis.ddc.brightness.queried;
    int contrast = writable && prj.diagnosis.ddc.contrast.queried;
    int any_level = brightness || contrast;

    EnableWindow(prj.room_combo, !prj.running);
    EnableWindow(prj.input_combo, pjl_inputs);
    EnableWindow(GetDlgItem(prj.hwnd, ID_PRJ_SWITCH_INPUT), pjl_inputs);
    EnableWindow(prj.level_edit, any_level);
    EnableWindow(prj.level_kind, any_level);
    EnableWindow(GetDlgItem(prj.hwnd, ID_PRJ_APPLY_LEVEL), any_level);
    EnableWindow(GetDlgItem(prj.hwnd, ID_PRJ_RESTORE),
                 writable && prj.original.valid);
    EnableWindow(GetDlgItem(prj.hwnd, ID_PRJ_DIAGNOSE), !prj.running);
    EnableWindow(GetDlgItem(prj.hwnd, ID_PRJ_QUERY_ROOM), !prj.running);
    EnableWindow(GetDlgItem(prj.hwnd, ID_PRJ_PATTERN), !prj.running);
    EnableWindow(GetDlgItem(prj.hwnd, ID_PRJ_COLOR), !prj.running);
    EnableWindow(GetDlgItem(prj.hwnd, ID_PRJ_COPY), !prj.running);
    EnableWindow(GetDlgItem(prj.hwnd, ID_PRJ_SAVE), !prj.running);
    EnableWindow(GetDlgItem(prj.hwnd, ID_PRJ_CLOSE), !prj.running);
    EnableWindow(GetDlgItem(prj.hwnd, ID_PRJ_SWITCH_INPUT), pjl_inputs);
    EnableWindow(GetDlgItem(prj.hwnd, ID_PRJ_APPLY_LEVEL), any_level);
    EnableWindow(GetDlgItem(prj.hwnd, ID_PRJ_RESTORE),
                 writable && prj.original.valid);
}

static DWORD WINAPI task_worker(LPVOID parameter)
{
    int task = (int)(INT_PTR)parameter;
    DWORD result = ERROR_SUCCESS;

    if (prj.context.log_file == NULL && prj.context.summary == NULL) {
        repair_context_init(&prj.context);
        prj.context.user_data = prj.hwnd;
        prj.context.progress = progress_callback;
        repair_log_begin(&prj.context);
    }
    if (task == ID_PRJ_DIAGNOSE || task == ID_PRJ_QUERY_ROOM) {
        PrjMatch match = PRJ_MATCH_NONE;
        const PrjDisplay *matched = NULL;
        int profile = -1;

        if (task == ID_PRJ_DIAGNOSE) {
            prj.diagnosis.config_load_result =
                (int)projector_config_load(&prj.config, &prj.context);
        }
        prj.diagnosis.config_errors = prj.config.error_count;
        prj.diagnosis.config_count = prj.config.valid_room_count;
        prj.diagnosis.config_loaded_count = prj.config.loaded_count;
        if (prj.diagnosis.config_load_result == PRJ_CONFIG_LOAD_OK &&
            prj.config.error_count > 0)
            prj.diagnosis.config_load_result = PRJ_CONFIG_LOAD_FAILED;
        prj.diagnosis.config = &prj.config;
        ZeroMemory(&prj.diagnosis.displays, sizeof(prj.diagnosis.displays));
        ZeroMemory(&prj.diagnosis.ddc, sizeof(prj.diagnosis.ddc));
        prj_pjl_init(&prj.diagnosis.pjl);
        prj.diagnosis.has_run = 0;
        prj.diagnosis.modified = 0;
        prj.diagnosis.level_write_attempted = 0;
        prj.diagnosis.level_write_sent = 0;
        prj.diagnosis.level_write_confirmed = 0;
        prj.diagnosis.level_before_valid = 0;
        prj.diagnosis.level_readback_valid = 0;
        prj.diagnosis.level_readback_error = 0;
        prj.diagnosis.input_before_valid = 0;
        prj.diagnosis.input_target = -1;
        prj.diagnosis.level_restore = 0;
        ZeroMemory(prj.diagnosis.restore_attempted,
                   sizeof(prj.diagnosis.restore_attempted));
        ZeroMemory(prj.diagnosis.restore_sent,
                   sizeof(prj.diagnosis.restore_sent));
        ZeroMemory(prj.diagnosis.restore_confirmed,
                   sizeof(prj.diagnosis.restore_confirmed));
        prj.diagnosis.observation[0] = L'\0';
        prj.diagnosis.manual_room = task == ID_PRJ_QUERY_ROOM;
        prj.diagnosis.profile_index = -1;
        prj.diagnosis.selected_display = -1;
        prj.diagnosis.display_collected = task == ID_PRJ_DIAGNOSE;
        clear_original();
        ++prj.generation;

        if (task == ID_PRJ_DIAGNOSE) {
            repair_progress(&prj.context, L"正在读取显示设备、EDID 和颜色设置...");
            projector_display_collect(&prj.diagnosis.displays, &prj.context);
            matched = projector_display_matched(&prj.diagnosis.displays,
                                                &prj.config, &profile, &match);
            prj.diagnosis.match = match;
            prj.diagnosis.profile_index = profile;
            if (profile >= 0 && profile < prj.config.count) {
                wcsncpy(prj.diagnosis.room, prj.config.devices[profile].room,
                        PRJ_ROOM_CCH - 1);
            }
            if (matched != NULL) {
                int i;
                for (i = 0; i < prj.diagnosis.displays.count; ++i) {
                    if (&prj.diagnosis.displays.displays[i] == matched) {
                        prj.diagnosis.selected_display = i;
                        wcsncpy(prj.write_device_path, matched->device_id,
                                PRJ_DEVICE_PATH_CCH - 1);
                    }
                }
                repair_progress(&prj.context, L"正在读取 DDC/CI 能力和图像参数...");
                projector_ddc_collect(&prj.diagnosis.displays.displays[
                                         prj.diagnosis.selected_display],
                                     &prj.diagnosis.ddc, &prj.context);
            }
        } else {
            prj.diagnosis.profile_index = prj.pending_profile;
            if (prj.diagnosis.profile_index >= 0) {
                wcsncpy(prj.diagnosis.room, prj.pending_room,
                        PRJ_ROOM_CCH - 1);
                prj.diagnosis.match = PRJ_MATCH_MANUAL;
            } else {
                prj.diagnosis.match = PRJ_MATCH_NONE;
            }
        }

        if (prj.diagnosis.profile_index >= 0 &&
            prj.diagnosis.profile_index < prj.config.count &&
            prj.config.devices[prj.diagnosis.profile_index].host_valid &&
            prj.config.devices[prj.diagnosis.profile_index].host[0] != L'\0') {
            const PrjDevice *device =
                &prj.config.devices[prj.diagnosis.profile_index];
            wcsncpy(prj.diagnosis.room, device->room, PRJ_ROOM_CCH - 1);
            repair_progress(&prj.context, L"正在查询已配置的 PJLink 设备...");
            projector_pjlink_query(device, &prj.diagnosis.pjl,
                                   &prj.diagnosis.pjl_result, &prj.context);
        } else {
            ZeroMemory(&prj.diagnosis.pjl_result,
                       sizeof(prj.diagnosis.pjl_result));
            prj.diagnosis.pjl_result.connection_state = PRJ_STATE_NOT_CONFIGURED;
        }
        projector_report_build(&prj.diagnosis, &prj.context);
    } else if (task == ID_PRJ_SWITCH_INPUT) {
        int code = prj.pending_code;
        int profile = prj.diagnosis.profile_index;
        const PrjDevice *device;
        if (!revalidate_for_write(profile, prj.write_device_path,
                                  sizeof(prj.write_device_path) /
                                      sizeof(prj.write_device_path[0]))) {
            clear_original();
            PostMessageW(prj.hwnd, WM_PRJ_DONE, ERROR_DEVICE_NOT_CONNECTED,
                         (LPARAM)task);
            return ERROR_DEVICE_NOT_CONNECTED;
        }
        device = &prj.config.devices[profile];
        prj.diagnosis.input_target = code;
        prj.diagnosis.input_before_valid =
            prj.diagnosis.pjl.query[PRJ_Q_INPUT] == PRJ_STATE_NORMAL;
        prj.diagnosis.input_before = prj.diagnosis.pjl.input;
        prj.diagnosis.pjl_result.current_input_after_write = -1;
        projector_pjlink_query(device, &prj.diagnosis.pjl,
                               &prj.diagnosis.pjl_result, &prj.context);
        if (!prj_input_write_allowed(PRJ_MATCH_UNIQUE,
                                     &prj.diagnosis.pjl, code)) {
            prj.diagnosis.pjl_result.error_code = ERROR_INVALID_STATE;
        } else if (prj.diagnosis.pjl.query[PRJ_Q_INPUT] == PRJ_STATE_NORMAL &&
                   prj.diagnosis.pjl.input == code) {
            prj.diagnosis.pjl_result.connected = 1;
            prj.diagnosis.pjl_result.write_confirmed = 1;
            prj.diagnosis.pjl_result.current_input_after_write = code;
            repair_log(&prj.context,
                       L"PJLink input %02X already current; no write sent", code);
        } else {
            projector_pjlink_switch_input(device, &prj.diagnosis.pjl, code,
                                          &prj.diagnosis.pjl_result,
                                          &prj.context);
            if (prj.diagnosis.pjl_result.current_input_after_write >= 0) {
                prj.diagnosis.pjl.input =
                    prj.diagnosis.pjl_result.current_input_after_write;
                prj.diagnosis.pjl.query[PRJ_Q_INPUT] = PRJ_STATE_NORMAL;
            }
        }
        projector_report_build(&prj.diagnosis, &prj.context);
    } else if (task == ID_PRJ_APPLY_LEVEL || task == ID_PRJ_RESTORE) {
        int contrast = prj.write_contrast;
        int profile = prj.diagnosis.profile_index;
        PrjDdcWriteResult write;
        PrjDisplay *display;
        if (!revalidate_for_write(profile, prj.write_device_path,
                                  sizeof(prj.write_device_path) /
                                      sizeof(prj.write_device_path[0]))) {
            clear_original();
            PostMessageW(prj.hwnd, WM_PRJ_DONE, ERROR_DEVICE_NOT_CONNECTED,
                         (LPARAM)task);
            return ERROR_DEVICE_NOT_CONNECTED;
        }
        display = &prj.diagnosis.displays.displays[
            prj.diagnosis.selected_display];
        if (task == ID_PRJ_RESTORE &&
            (prj.original.profile != profile ||
             prj.original.generation != prj.generation ||
             wcscmp(prj.original.device_path, prj.write_device_path) != 0)) {
            clear_original();
            result = ERROR_INVALID_STATE;
        } else if (task == ID_PRJ_RESTORE) {
            prj.diagnosis.level_restore = 1;
            if (prj.original.brightness_valid) {
                int channel = 0;
                prj.diagnosis.restore_attempted[channel] = 1;
                prj.diagnosis.restore_target[channel] = prj.original.brightness;
                (void)projector_ddc_write_level(
                    display, &prj.diagnosis.ddc, PRJ_MATCH_UNIQUE, 0,
                    prj.original.brightness, &write, &prj.context);
                prj.diagnosis.restore_sent[channel] = write.sent;
                prj.diagnosis.restore_confirmed[channel] = write.confirmed;
                prj.diagnosis.restore_before[channel] = write.before;
                prj.diagnosis.restore_readback[channel] = write.readback;
                prj.diagnosis.restore_error[channel] = write.readback_error;
                if (write.confirmed) prj.original.brightness_valid = 0;
            }
            if (prj.original.contrast_valid) {
                int channel = 1;
                prj.diagnosis.restore_attempted[channel] = 1;
                prj.diagnosis.restore_target[channel] = prj.original.contrast;
                (void)projector_ddc_write_level(
                    display, &prj.diagnosis.ddc, PRJ_MATCH_UNIQUE, 1,
                    prj.original.contrast, &write, &prj.context);
                prj.diagnosis.restore_sent[channel] = write.sent;
                prj.diagnosis.restore_confirmed[channel] = write.confirmed;
                prj.diagnosis.restore_before[channel] = write.before;
                prj.diagnosis.restore_readback[channel] = write.readback;
                prj.diagnosis.restore_error[channel] = write.readback_error;
                if (write.confirmed) prj.original.contrast_valid = 0;
            }
            prj.original.valid = prj.original.brightness_valid ||
                                prj.original.contrast_valid;
        } else {
            prj.diagnosis.level_restore = 0;
            if (!prj.original.valid) {
                prj.original.profile = profile;
                prj.original.generation = prj.generation;
                prj.original.device_path[0] = L'\0';
                wcsncpy(prj.original.device_path, prj.write_device_path,
                        PRJ_DEVICE_PATH_CCH - 1);
            }
            prj.diagnosis.level_write_attempted = 1;
            prj.diagnosis.level_write_confirmed = 0;
            prj.diagnosis.level_write_contrast = contrast;
            prj.diagnosis.level_write_target = (int)prj.pending_level;
            prj.diagnosis.level_readback_valid = 0;
            prj.diagnosis.level_readback_error = 0;
            (void)projector_ddc_write_level(display, &prj.diagnosis.ddc,
                                            prj.diagnosis.match, contrast,
                                            (int)prj.pending_level, &write,
                                            &prj.context);
            if (write.sent) {
                prj.diagnosis.level_before_value = write.before;
                prj.diagnosis.level_before_valid = write.before >= 0;
                prj.diagnosis.level_write_sent = write.sent;
                prj.diagnosis.level_write_confirmed = write.confirmed;
                prj.diagnosis.level_readback = write.readback;
                prj.diagnosis.level_readback_valid = write.readback >= 0;
                prj.diagnosis.level_readback_error = write.readback_error;
                /* 即使回读失败，SetVCPFeature 也可能已经生效，必须保留原值供恢复。 */
                if (contrast) {
                    if (!prj.original.contrast_valid) {
                        prj.original.contrast = write.before;
                        prj.original.contrast_valid = write.before >= 0;
                    }
                } else if (!prj.original.brightness_valid) {
                    prj.original.brightness = write.before;
                    prj.original.brightness_valid = write.before >= 0;
                }
                prj.original.valid = 1;
                prj.diagnosis.modified = 1;
            }
        }
        projector_report_build(&prj.diagnosis, &prj.context);
    }

    PostMessageW(prj.hwnd, WM_PRJ_DONE, (WPARAM)result, (LPARAM)task);
    return result;
}

static void clear_original(void)
{
    ZeroMemory(&prj.original, sizeof(prj.original));
    prj.original.profile = -1;
}

/* 写入前重新采集身份，防止检测后热插拔或换到另一台投影仪。 */
static int revalidate_for_write(int expected_profile, wchar_t *path,
                                size_t path_cch)
{
    PrjDisplayList fresh;
    PrjMatch match = PRJ_MATCH_NONE;
    int profile = -1;
    const PrjDisplay *matched;
    int i;

    projector_display_collect(&fresh, &prj.context);
    matched = projector_display_matched(&fresh, &prj.config, &profile, &match);
    if (match != PRJ_MATCH_UNIQUE || matched == NULL ||
        profile != expected_profile || prj.diagnosis.manual_room ||
        prj.diagnosis.selected_display < 0)
        return 0;
    /* 没有稳定设备路径时不能证明是同一台监视器，禁止写入。 */
    if (path == NULL || path[0] == L'\0' || matched->device_id[0] == L'\0')
        return 0;
    if (wcscmp(path, matched->device_id) != 0) return 0;
    /* 用新鲜 HMONITOR/EDID 替换快照，但保留报告中的其余数据由后续重建。 */
    for (i = 0; i < fresh.count; ++i) {
        if (&fresh.displays[i] == matched) {
            prj.diagnosis.displays.displays[prj.diagnosis.selected_display] =
                fresh.displays[i];
            break;
        }
    }
    prj.diagnosis.match = PRJ_MATCH_UNIQUE;
    prj.diagnosis.profile_index = profile;
    wcsncpy(path, matched->device_id, path_cch - 1);
    path[path_cch - 1] = L'\0';
    return 1;
}

static void start_task(int task)
{
    if (prj.running) return;
    if (task == ID_PRJ_QUERY_ROOM) {
        int selected = (int)SendMessageW(prj.room_combo, CB_GETCURSEL, 0, 0);
        prj.pending_profile = selected >= 0
                                  ? (int)SendMessageW(prj.room_combo,
                                                      CB_GETITEMDATA,
                                                      selected, 0) : -1;
        prj.pending_room[0] = L'\0';
        if (prj.pending_profile >= 0)
            wcsncpy(prj.pending_room,
                    prj.config.devices[prj.pending_profile].room,
                    PRJ_ROOM_CCH - 1);
    }
    prj.task = task;
    prj.running = 1;
    SetWindowTextW(prj.result,
                    L"正在执行当前任务，完成后会更新报告。\r\n\r\n"
                    L"复制和保存将在任务结束后可用，避免把旧结果当成新结果。");
    EnableWindow(GetDlgItem(prj.hwnd, ID_PRJ_COPY), FALSE);
    EnableWindow(GetDlgItem(prj.hwnd, ID_PRJ_SAVE), FALSE);
    refresh_controls();
    SendMessageW(prj.progress, PBM_SETMARQUEE, TRUE, 40);
    ShowWindow(prj.progress, SW_SHOW);
    prj.worker = CreateThread(NULL, 0, task_worker,
                              (LPVOID)(INT_PTR)task, 0, NULL);
    if (prj.worker == NULL) {
        prj.running = 0;
        refresh_controls();
        set_status(L"无法启动后台任务，请重新打开程序。");
    }
}

static void copy_report(void)
{
    int length = (int)wcslen(prj.diagnosis.output);
    HGLOBAL memory;
    wchar_t *text;
    int ok = 0;
    if (length == 0 || prj.running || !OpenClipboard(prj.hwnd)) {
        set_status(L"当前无法复制。请等待检测完成后重试，或使用“保存报告”。");
        return;
    }
    EmptyClipboard();
    memory = GlobalAlloc(GMEM_MOVEABLE, (length + 1) * sizeof(wchar_t));
    if (memory) {
        text = (wchar_t *)GlobalLock(memory);
        if (text) {
            wcscpy(text, prj.diagnosis.output);
            GlobalUnlock(memory);
            if (SetClipboardData(CF_UNICODETEXT, memory) != NULL) {
                ok = 1;
                memory = NULL;
            }
        }
        if (memory) GlobalFree(memory);
    }
    CloseClipboard();
    set_status(ok ? L"完整结果已复制，可粘贴给运维人员。"
                  : L"复制失败，请改用“保存报告”。");
}

static void save_report(void)
{
    wchar_t path[MAX_PATH] = {0};
    wchar_t temporary[MAX_PATH] = {0};
    OPENFILENAMEW dialog;
    SYSTEMTIME now;
    HANDLE file = INVALID_HANDLE_VALUE;
    DWORD written;
    int ok = 0;
    int bytes = 0;
    char *utf8 = NULL;
    GetLocalTime(&now);
    _snwprintf(path, MAX_PATH,
               L"projector-report_%04u%02u%02u_%02u%02u%02u.txt",
               now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
               now.wSecond);
    ZeroMemory(&dialog, sizeof(dialog));
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = prj.hwnd;
    dialog.lpstrFilter = L"文本报告 (*.txt)\0*.txt\0所有文件 (*.*)\0*.*\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    dialog.lpstrDefExt = L"txt";
    if (!GetSaveFileNameW(&dialog) || prj.running) return;
    if (_snwprintf(temporary, MAX_PATH, L"%ls.tmp", path) >= MAX_PATH) return;

    bytes = WideCharToMultiByte(CP_UTF8, 0, prj.diagnosis.output, -1,
                                NULL, 0, NULL, NULL);
    if (bytes <= 0) goto cleanup;
    utf8 = (char *)HeapAlloc(GetProcessHeap(), 0, (size_t)bytes);
    if (utf8 == NULL ||
        WideCharToMultiByte(CP_UTF8, 0, prj.diagnosis.output, -1,
                            utf8, bytes, NULL, NULL) != bytes)
        goto cleanup;

    file = CreateFileW(temporary, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                       FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) goto cleanup;
    {
        const unsigned char bom[3] = {0xEF, 0xBB, 0xBF};
        if (!WriteFile(file, bom, sizeof(bom), &written, NULL) ||
            written != sizeof(bom) ||
            !WriteFile(file, utf8, (DWORD)(bytes - 1), &written, NULL) ||
            written != (DWORD)(bytes - 1) ||
            !FlushFileBuffers(file))
            goto cleanup;
    }
    CloseHandle(file);
    file = INVALID_HANDLE_VALUE;
    if (!MoveFileExW(temporary, path, MOVEFILE_REPLACE_EXISTING)) goto cleanup;
    ok = 1;

cleanup:
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    if (utf8 != NULL) HeapFree(GetProcessHeap(), 0, utf8);
    if (!ok) {
        DeleteFileW(temporary);
        MessageBoxW(prj.hwnd, L"报告未能完整保存。请检查磁盘空间和目录权限，或改用“复制结果”。",
                    PRJ_UI_TITLE, MB_OK | MB_ICONWARNING);
    } else {
        set_status(path);
    }
}

static void populate_rooms(void)
{
    int i;
    SendMessageW(prj.room_combo, CB_RESETCONTENT, 0, 0);
    for (i = 0; i < prj.config.count; ++i) {
        if (prj.config.devices[i].valid && prj.config.devices[i].room[0]) {
            int index = (int)SendMessageW(prj.room_combo, CB_ADDSTRING, 0,
                                          (LPARAM)prj.config.devices[i].room);
            SendMessageW(prj.room_combo, CB_SETITEMDATA, index, (LPARAM)i);
        }
    }
    if (SendMessageW(prj.room_combo, CB_GETCOUNT, 0, 0) > 0)
        SendMessageW(prj.room_combo, CB_SETCURSEL, 0, 0);
}

static void populate_inputs(void)
{
    int i;
    const PrjDevice *device = NULL;
    SendMessageW(prj.input_combo, CB_RESETCONTENT, 0, 0);
    if (prj.diagnosis.profile_index >= 0)
        device = &prj.config.devices[prj.diagnosis.profile_index];
    for (i = 0; i < prj.diagnosis.pjl.input_count; ++i) {
        int code = prj.diagnosis.pjl.inputs[i];
        int index = (int)SendMessageW(
            prj.input_combo, CB_ADDSTRING, 0,
            (LPARAM)projector_report_input_name(device, code));
        SendMessageW(prj.input_combo, CB_SETITEMDATA, index, code);
        if (code == prj.diagnosis.pjl.input)
            SendMessageW(prj.input_combo, CB_SETCURSEL, index, 0);
    }
}

static void confirm_and_switch(void)
{
    int selected = (int)SendMessageW(prj.input_combo, CB_GETCURSEL, 0, 0);
    int code = selected >= 0 ? (int)SendMessageW(prj.input_combo,
                                                 CB_GETITEMDATA, selected, 0) : -1;
    wchar_t prompt[512];
    if (!prj_input_write_allowed(prj.diagnosis.match, &prj.diagnosis.pjl, code))
        return;
    _snwprintf(prompt, 512,
               L"将把投影仪输入源切换为 %02X。\n\n画面可能短暂中断；程序只会发送这一项命令，不会开关电源。设备返回 OK 后还会重新读取输入状态。\n\n是否继续？",
               code);
    if (MessageBoxW(prj.hwnd, prompt, L"确认切换输入源",
                    MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
        return;
    prj.pending_code = code;
    start_task(ID_PRJ_SWITCH_INPUT);
}

static void confirm_and_set_level(int contrast)
{
    BOOL translated = FALSE;
    UINT value = GetDlgItemInt(prj.hwnd, ID_PRJ_LEVEL, &translated, FALSE);
    PrjDdcValue *current = contrast ? &prj.diagnosis.ddc.contrast
                                   : &prj.diagnosis.ddc.brightness;
    wchar_t prompt[512];
    if (!translated || !prj_level_write_allowed(prj.diagnosis.match,
                                                current->maximum, (int)value)) {
        MessageBoxW(prj.hwnd, L"请输入设备允许范围内的整数。未确认设备身份或能力时不能修改。",
                    PRJ_UI_TITLE, MB_OK | MB_ICONINFORMATION);
        return;
    }
    _snwprintf(prompt, 512,
               L"%s：原值 %d，目标值 %u，设备最大值 %d。\n\n修改后程序会回读确认。是否继续？",
               contrast ? L"对比度" : L"亮度", current->value, value,
               current->maximum);
    if (MessageBoxW(prj.hwnd, prompt, L"确认修改显示参数",
                    MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
        return;
    /* 原值在后台写前重新读取成功后保存，避免使用过期缓存。 */
    prj.write_contrast = contrast;
    prj.pending_level = (UINT)value;
    start_task(ID_PRJ_APPLY_LEVEL);
}

static LRESULT CALLBACK ui_proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    switch (message) {
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    case WM_PRJ_PROGRESS:
        set_status((const wchar_t *)lp);
        return 0;
    case WM_PRJ_DONE:
        prj.running = 0;
        SendMessageW(prj.progress, PBM_SETMARQUEE, FALSE, 0);
        ShowWindow(prj.progress, SW_HIDE);
        projector_report_build(&prj.diagnosis, &prj.context);
        SetWindowTextW(prj.result, prj.diagnosis.output);
        if (lp == ID_PRJ_DIAGNOSE) populate_rooms();
        populate_inputs();
        if (prj.diagnosis.ddc.brightness.queried) {
            SendMessageW(prj.level_kind, CB_SETCURSEL, 0, 0);
            SetDlgItemInt(hwnd, ID_PRJ_LEVEL,
                          (UINT)prj.diagnosis.ddc.brightness.value, FALSE);
        } else if (prj.diagnosis.ddc.contrast.queried) {
            SendMessageW(prj.level_kind, CB_SETCURSEL, 1, 0);
            SetDlgItemInt(hwnd, ID_PRJ_LEVEL,
                          (UINT)prj.diagnosis.ddc.contrast.value, FALSE);
        }
        refresh_controls();
        if (prj.worker) {
            CloseHandle(prj.worker);
            prj.worker = NULL;
        }
        if (lp == ID_PRJ_SWITCH_INPUT || lp == ID_PRJ_APPLY_LEVEL ||
            lp == ID_PRJ_RESTORE) {
            int answer = MessageBoxW(
                hwnd, L"操作已结束。画面是否恢复或有所改善？\n\n"
                      L"“是/否/无法判断”只会记录到本次报告，用于交给运维者，不会作为硬件故障结论。",
                L"记录画面观察", MB_YESNOCANCEL | MB_ICONQUESTION);
            if (answer == IDYES)
                wcscpy(prj.diagnosis.observation, L"是，画面恢复或改善");
            else if (answer == IDNO)
                wcscpy(prj.diagnosis.observation, L"否，画面没有改善");
            else
                wcscpy(prj.diagnosis.observation, L"无法判断");
            projector_report_build(&prj.diagnosis, &prj.context);
            SetWindowTextW(prj.result, prj.diagnosis.output);
        }
        if (wp == ERROR_DEVICE_NOT_CONNECTED) {
            set_status(L"检测到显示设备或身份已变化，已取消本次写入。请重新检测并核对设备后再操作。");
        } else {
            set_status(prj.diagnosis.conclusion);
        }
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_PRJ_DIAGNOSE:
            start_task(ID_PRJ_DIAGNOSE);
            return 0;
        case ID_PRJ_QUERY_ROOM:
            start_task(ID_PRJ_QUERY_ROOM);
            return 0;
        case ID_PRJ_PATTERN:
            projector_testpattern_show(GetModuleHandleW(NULL), hwnd);
            return 0;
        case ID_PRJ_SWITCH_INPUT:
            confirm_and_switch();
            return 0;
        case ID_PRJ_LEVEL_KIND:
            if (HIWORD(wp) == CBN_SELCHANGE) {
                int selected = (int)SendMessageW(prj.level_kind,
                                                  CB_GETCURSEL, 0, 0);
                PrjDdcValue *value = selected == 1
                                         ? &prj.diagnosis.ddc.contrast
                                         : &prj.diagnosis.ddc.brightness;
                if (value->queried)
                    SetDlgItemInt(hwnd, ID_PRJ_LEVEL, (UINT)value->value, FALSE);
                else
                    SetWindowTextW(prj.level_edit, L"");
            }
            return 0;
        case ID_PRJ_APPLY_LEVEL: {
            int selected = (int)SendMessageW(prj.level_kind, CB_GETCURSEL, 0, 0);
            int contrast = selected == 1;
            prj.write_contrast = contrast;
            confirm_and_set_level(contrast);
            return 0;
        }
        case ID_PRJ_RESTORE:
            if (prj.original.valid) {
                if (MessageBoxW(hwnd,
                                L"将尝试把本次记录的亮度/对比度恢复到修改前的值。\n\n"
                                L"程序会先重新核对显示设备，并在写入后回读；若当前设备已变化或某项恢复失败，会保留可重试状态。\n"
                                L"注意：这也会覆盖本次修改之后由其他人再次调整的参数。是否继续？",
                                L"确认恢复原值",
                                MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDYES)
                    start_task(ID_PRJ_RESTORE);
            }
            return 0;
        case ID_PRJ_COLOR:
            projector_open_color_management(hwnd);
            return 0;
        case ID_PRJ_COPY:
            copy_report();
            return 0;
        case ID_PRJ_SAVE:
            save_report();
            return 0;
        case ID_PRJ_CLOSE:
            if (!prj.running) DestroyWindow(hwnd);
            return 0;
        }
        return 0;
    case WM_CLOSE:
        if (prj.running) {
            MessageBoxW(hwnd, L"检测或写入仍在进行，请等待完成，避免中断设备操作。",
                        PRJ_UI_TITLE, MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        repair_log_end(&prj.context);
        repair_summary_free(&prj.context);
        if (prj.parent && IsWindow(prj.parent)) {
            EnableWindow(prj.parent, TRUE);
            SetForegroundWindow(prj.parent);
        }
        if (prj.font) DeleteObject(prj.font);
        if (prj.title_font) DeleteObject(prj.title_font);
        if (prj.brush) DeleteObject(prj.brush);
        prj.hwnd = NULL;
        return 0;
    }
    return DefWindowProcW(hwnd, message, wp, lp);
}

static HWND control(const wchar_t *cls, const wchar_t *text, DWORD style,
                    int x, int y, int w, int h, int id)
{
    HWND result = CreateWindowExW(0, cls, text,
                                  WS_CHILD | WS_VISIBLE | style,
                                  x, y, w, h, prj.hwnd,
                                  (HMENU)(INT_PTR)id, GetModuleHandleW(NULL),
                                  NULL);
    SendMessageW(result, WM_SETFONT, (WPARAM)prj.font, TRUE);
    return result;
}

int projector_ui_is_open(void)
{
    return prj.hwnd != NULL && IsWindow(prj.hwnd);
}

int projector_ui_is_busy(void)
{
    return projector_ui_is_open() && prj.running;
}

int projector_ui_show(HINSTANCE instance, HWND parent)
{
    WNDCLASSW wc;
    RECT area;
    INITCOMMONCONTROLSEX common;
    int x, y;
    if (projector_ui_is_open()) {
        ShowWindow(prj.hwnd, SW_RESTORE);
        SetForegroundWindow(prj.hwnd);
        return 0;
    }
    ZeroMemory(&prj, sizeof(prj));
    common.dwSize = sizeof(common);
    common.dwICC = ICC_PROGRESS_CLASS;
    InitCommonControlsEx(&common);
    prj.parent = parent;
    prj.diagnosis.profile_index = -1;
    prj.diagnosis.selected_display = -1;
    prj_pjl_init(&prj.diagnosis.pjl);
    prj_config_init(&prj.config);
    repair_context_init(&prj.context);
    prj.context.progress = progress_callback;
    repair_log_begin(&prj.context);
    prj.diagnosis.config_load_result =
        (int)projector_config_load(&prj.config, &prj.context);

    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = ui_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = PRJ_UI_CLASS;
    RegisterClassW(&wc);
    prj.font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    prj.title_font = CreateFontW(-24, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                 DEFAULT_PITCH | FF_DONTCARE,
                                 L"Microsoft YaHei UI");
    prj.brush = CreateSolidBrush(RGB(255, 255, 255));
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    x = (area.right - area.left - 900) / 2;
    y = (area.bottom - area.top - 700) / 2;
    prj.hwnd = CreateWindowExW(0, PRJ_UI_CLASS, PRJ_UI_TITLE,
                               WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU |
                                   WS_MINIMIZEBOX,
                               x < 0 ? 0 : x, y < 0 ? 0 : y, 900, 700,
                               NULL, NULL, instance, NULL);
    if (!prj.hwnd) {
        if (parent) EnableWindow(parent, TRUE);
        return 1;
    }

    SendMessageW(control(L"STATIC", L"投影仪诊断", SS_LEFT,
                         24, 18, 500, 34, 0),
                 WM_SETFONT, (WPARAM)prj.title_font, TRUE);
    control(L"STATIC",
            L"先看结论和下一步。未确认设备身份时只能只读检测；不会自动改分辨率、Gamma、ICC 或电源。",
            SS_LEFT, 24, 56, 830, 24, 0);
    prj.status = control(L"STATIC", L"即将开始检测...", SS_LEFT,
                         24, 86, 830, 26, 0);
    prj.progress = CreateWindowExW(0, PROGRESS_CLASSW, NULL,
                                   WS_CHILD | PBS_MARQUEE,
                                   24, 116, 832, 8, prj.hwnd,
                                   (HMENU)(INT_PTR)ID_PRJ_PROGRESS,
                                   instance, NULL);
    prj.result = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                 WS_CHILD | WS_VISIBLE | WS_VSCROLL |
                                     ES_MULTILINE | ES_READONLY |
                                     ES_AUTOVSCROLL,
                                 24, 134, 832, 370, prj.hwnd,
                                 (HMENU)(INT_PTR)ID_PRJ_RESULT, instance, NULL);
    SendMessageW(prj.result, WM_SETFONT, (WPARAM)prj.font, TRUE);

    prj.room_combo = control(L"COMBOBOX", NULL,
                             CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,
                             24, 518, 160, 220, ID_PRJ_ROOM);
    control(L"BUTTON", L"按房间只读查询", BS_PUSHBUTTON | WS_TABSTOP,
            194, 516, 142, 34, ID_PRJ_QUERY_ROOM);
    control(L"BUTTON", L"全屏测试图", BS_PUSHBUTTON | WS_TABSTOP,
            346, 516, 112, 34, ID_PRJ_PATTERN);
    control(L"BUTTON", L"颜色管理", BS_PUSHBUTTON | WS_TABSTOP,
            468, 516, 100, 34, ID_PRJ_COLOR);
    control(L"BUTTON", L"复制结果", BS_PUSHBUTTON | WS_TABSTOP,
            578, 516, 96, 34, ID_PRJ_COPY);
    control(L"BUTTON", L"保存报告", BS_PUSHBUTTON | WS_TABSTOP,
            684, 516, 84, 34, ID_PRJ_SAVE);

    prj.input_combo = control(L"COMBOBOX", NULL,
                              CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,
                              24, 566, 180, 220, ID_PRJ_INPUT);
    control(L"BUTTON", L"切换输入源", BS_PUSHBUTTON | WS_TABSTOP,
            214, 604, 112, 30, ID_PRJ_SWITCH_INPUT);
    prj.level_kind = control(L"COMBOBOX", NULL,
                             CBS_DROPDOWNLIST | WS_TABSTOP,
                             214, 566, 92, 160, ID_PRJ_LEVEL_KIND);
    SendMessageW(prj.level_kind, CB_ADDSTRING, 0, (LPARAM)L"亮度");
    SendMessageW(prj.level_kind, CB_ADDSTRING, 0, (LPARAM)L"对比度");
    SendMessageW(prj.level_kind, CB_SETCURSEL, 0, 0);
    prj.level_edit = control(L"EDIT", L"",
                             WS_BORDER | ES_NUMBER | WS_TABSTOP,
                             314, 566, 52, 28, ID_PRJ_LEVEL);
    control(L"BUTTON", L"应用参数", BS_PUSHBUTTON | WS_TABSTOP,
            376, 564, 92, 34, ID_PRJ_APPLY_LEVEL);
    control(L"BUTTON", L"恢复本次原值", BS_PUSHBUTTON | WS_TABSTOP,
            478, 564, 126, 34, ID_PRJ_RESTORE);
    control(L"BUTTON", L"重新检测", BS_PUSHBUTTON | WS_TABSTOP,
            24, 610, 112, 34, ID_PRJ_DIAGNOSE);
    control(L"BUTTON", L"关闭", BS_PUSHBUTTON | WS_TABSTOP,
            752, 610, 104, 34, ID_PRJ_CLOSE);

    populate_rooms();
    refresh_controls();
    if (parent) EnableWindow(parent, FALSE);
    prj.context.user_data = prj.hwnd;
    ShowWindow(prj.hwnd, SW_SHOW);
    UpdateWindow(prj.hwnd);
    start_task(ID_PRJ_DIAGNOSE);
    return 0;
}
