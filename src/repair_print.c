#include "repair_print.h"
#include "repair_log.h"
#include "repair_policy.h"

#include "device_policy.h"

#include <winspool.h>
#include <setupapi.h>
#include <initguid.h>

DEFINE_GUID(GUID_DEVINTERFACE_USBPRINT_DIAG,
            0x28d78fad, 0x5a12, 0x11d1, 0xae, 0x5b,
            0x00, 0x00, 0xf8, 0x03, 0xa8, 0xc2);

static void append_hint(wchar_t *hints, size_t cch, const wchar_t *text)
{
    size_t used = wcslen(hints);
    if (used + 1 < cch) {
        wcsncat(hints, text, cch - used - 1);
    }
}

static void device_hint_text(unsigned int hints, wchar_t *text, size_t cch)
{
    text[0] = L'\0';
    if (hints & DEVICE_HINT_JAM)
        append_hint(text, cch, L"Windows 明确报告卡纸：先查看打印机面板指示，按官方图示检查进纸口、出纸口和双面单元；不要强行抽纸。");
    if (hints & DEVICE_HINT_PAPER)
        append_hint(text, cch, L"缺纸或纸张异常：检查纸盒是否有纸、纸张尺寸/导纸板是否匹配，并重新放纸。");
    if (hints & DEVICE_HINT_DOOR)
        append_hint(text, cch, L"机盖或检修门未关好：按面板提示重新关紧。");
    if (hints & DEVICE_HINT_OUTPUT_FULL)
        append_hint(text, cch, L"出纸区域已满或被遮挡：取走纸张并检查是否有碎纸。");
    if (hints & DEVICE_HINT_TONER)
        append_hint(text, cch, L"墨粉/墨盒不足或需要更换：以打印机面板和耗材型号为准。");
    if (hints & DEVICE_HINT_OFFLINE)
        append_hint(text, cch, L"打印机或连接被标记为脱机：检查电源和连接线；共享打印机请到主机检查，不要随意重置设备。");
    if (hints & DEVICE_HINT_PAUSED)
        append_hint(text, cch, L"打印队列已暂停：可在“打开打印队列”的“打印机”菜单中检查是否勾选暂停打印。");
    if (hints & DEVICE_HINT_INTERVENTION)
        append_hint(text, cch, L"需要在打印机面板人工处理。Windows 未提供具体原因，不能据此断定为卡纸；请查看面板文字或错误代码。");
    if (hints & DEVICE_HINT_SERVER)
        append_hint(text, cch, L"Windows 报告打印机或打印服务器状态未知：请检查共享主机、网络和设备面板；仅凭此状态不能确定主机已经离线。");
    if (hints & DEVICE_HINT_UNKNOWN_ERROR)
        append_hint(text, cch, L"Windows 仅报告设备错误，未给出具体原因：请查看打印机面板，并把日志中的驱动、端口和状态码交给 IT。");
    if (hints & DEVICE_HINT_UNAVAILABLE)
        append_hint(text, cch, L"打印机当前不可用：检查电源、连接线和共享主机。");
    if (hints & DEVICE_HINT_POWER_SAVE)
        append_hint(text, cch, L"设备可能处于节能/休眠状态：按面板唤醒键或等待预热。");
}

static void record_printer_target(RepairContext *context,
                                  const PRINTER_INFO_2W *info,
                                  const wchar_t *host,
                                  unsigned int hints, int shared,
                                  DevicePortKind port_kind)
{
    PrinterTarget *target;
    const wchar_t *name = info->pPrinterName ? info->pPrinterName : L"未知打印机";

    if (context->printer_count >= REPAIR_MAX_PRINTERS) {
        context->printer_list_truncated = 1;
        return;
    }
    target = &context->printers[context->printer_count++];
    wcsncpy(target->name, name, REPAIR_PRINTER_CCH - 1);
    target->name[REPAIR_PRINTER_CCH - 1] = L'\0';
    target->shared = shared;
    target->local_device = !shared &&
        (port_kind == DEVICE_PORT_USB || port_kind == DEVICE_PORT_LOCAL);
    target->hints = hints;
    wcsncpy(target->host, host, REPAIR_PRINTER_CCH - 1);
    target->host[REPAIR_PRINTER_CCH - 1] = L'\0';
}

static void report_local_jobs(RepairContext *context, const wchar_t *name,
                              int announce)
{
    HANDLE printer = NULL;
    JOB_INFO_2W *jobs = NULL;
    DWORD needed = 0;
    DWORD returned = 0;
    DWORD error;
    DWORD i;

    if (!OpenPrinterW((LPWSTR)name, &printer, NULL)) {
        repair_log(context, L"OpenPrinter for job diagnostics failed: %s, %lu",
                   name, GetLastError());
        return;
    }
    if (!EnumJobsW(printer, 0, 64, 2, NULL, 0, &needed, &returned)) {
        error = GetLastError();
        if (error != ERROR_INSUFFICIENT_BUFFER || needed == 0) {
            repair_log(context, L"EnumJobs size query failed for %s: %lu", name, error);
            ClosePrinter(printer);
            return;
        }
    }
    jobs = (JOB_INFO_2W *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, needed);
    if (jobs == NULL) {
        ClosePrinter(printer);
        return;
    }
    if (!EnumJobsW(printer, 0, 64, 2, (LPBYTE)jobs, needed,
                   &needed, &returned)) {
        repair_log(context, L"EnumJobs failed for %s: %lu", name, GetLastError());
        HeapFree(GetProcessHeap(), 0, jobs);
        ClosePrinter(printer);
        return;
    }

    for (i = 0; i < returned; ++i) {
        repair_log(context,
                   L"Job: printer=%s id=%lu document=%s user=%s status=0x%08lX",
                   name, jobs[i].JobId,
                   jobs[i].pDocument ? jobs[i].pDocument : L"(unknown)",
                   jobs[i].pUserName ? jobs[i].pUserName : L"(unknown)",
                   jobs[i].Status);
        if (announce && (jobs[i].Status & JOB_STATUS_ERROR)) {
            repair_summary(context, L"%s：有打印任务报告错误。可打开打印队列查看；取消任务前请确认文档可以重新打印。",
                           name);
        }
        if (announce && (jobs[i].Status & JOB_STATUS_PAPEROUT)) {
            repair_summary(context, L"%s：等待打印的任务报告缺纸，请检查纸盒。", name);
        }
        if (announce && (jobs[i].Status & JOB_STATUS_OFFLINE)) {
            repair_summary(context, L"%s：打印任务报告打印机离线，请到设备和共享主机上检查连接。", name);
        }
    }

    HeapFree(GetProcessHeap(), 0, jobs);
    ClosePrinter(printer);
}

static void report_printer_state(RepairContext *context,
                                 const PRINTER_INFO_2W *info, int announce)
{
    wchar_t device_text[1536] = {0};
    wchar_t host[REPAIR_PRINTER_CCH] = {0};
    DeviceSignals signals;
    unsigned int hint_flags;
    DevicePortKind port_kind = device_policy_port_kind(info->pPortName);
    DWORD status = info->Status;
    DWORD attributes = info->Attributes;
    DEVMODEW *devmode = info->pDevMode;
    int shared = device_policy_shared_host(info->pPrinterName, info->pServerName,
                                           host, REPAIR_PRINTER_CCH);
    if (!shared) {
        shared = device_policy_shared_host(info->pPortName, NULL,
                                           host, REPAIR_PRINTER_CCH);
    }

    ZeroMemory(&signals, sizeof(signals));
    signals.paper_jam = (status & PRINTER_STATUS_PAPER_JAM) != 0;
    signals.paper_out = (status & PRINTER_STATUS_PAPER_OUT) != 0;
    signals.paper_problem = (status & PRINTER_STATUS_PAPER_PROBLEM) != 0;
    signals.door_open = (status & PRINTER_STATUS_DOOR_OPEN) != 0;
    signals.output_bin_full = (status & PRINTER_STATUS_OUTPUT_BIN_FULL) != 0;
    signals.toner_low = (status & PRINTER_STATUS_TONER_LOW) != 0;
    signals.no_toner = (status & PRINTER_STATUS_NO_TONER) != 0;
    signals.offline = (status & PRINTER_STATUS_OFFLINE) != 0;
    signals.work_offline = (attributes & PRINTER_ATTRIBUTE_WORK_OFFLINE) != 0;
    signals.paused = (status & PRINTER_STATUS_PAUSED) != 0;
    signals.user_intervention = (status & PRINTER_STATUS_USER_INTERVENTION) != 0;
    signals.server_unknown = (status & PRINTER_STATUS_SERVER_UNKNOWN) != 0;
#ifndef PRINTER_STATUS_SERVER_OFFLINE
#define PRINTER_STATUS_SERVER_OFFLINE 0x02000000
#endif
    signals.server_offline = (status & PRINTER_STATUS_SERVER_OFFLINE) != 0;
    signals.error = (status & PRINTER_STATUS_ERROR) != 0;
    signals.not_available = (status & PRINTER_STATUS_NOT_AVAILABLE) != 0;
    signals.power_save = (status & PRINTER_STATUS_POWER_SAVE) != 0;
    hint_flags = device_policy_classify(&signals);
    device_hint_text(hint_flags, device_text, REPAIR_PATH_CCH);

    repair_log(context,
               L"Printer: %s | server=%s | port=%s kind=%d | driver=%s | jobs=%lu | status=0x%08lX | attributes=0x%08lX",
               info->pPrinterName ? info->pPrinterName : L"(unknown)",
               info->pServerName ? info->pServerName : L"(local)",
               info->pPortName ? info->pPortName : L"(unknown)", port_kind,
               info->pDriverName ? info->pDriverName : L"(unknown)",
               info->cJobs, status, attributes);
    if (devmode != NULL) {
        repair_log(context,
                   L"Defaults: printer=%s orientation=%ld paper=%ld copies=%ld duplex=%ld",
                   info->pPrinterName ? info->pPrinterName : L"(unknown)",
                   (devmode->dmFields & DM_ORIENTATION) ? devmode->dmOrientation : 0,
                   (devmode->dmFields & DM_PAPERSIZE) ? devmode->dmPaperSize : 0,
                   (devmode->dmFields & DM_COPIES) ? devmode->dmCopies : 0,
                   (devmode->dmFields & DM_DUPLEX) ? devmode->dmDuplex : 0);
    }

    record_printer_target(context, info, host, hint_flags, shared, port_kind);

    if (shared) {
        ++context->remote_printers;
        if (announce) {
            repair_summary(context,
                           L"%s：这是由 %s 提供的共享打印机。请在打印主机 %s 上运行本工具或检查设备面板；当前电脑无法代替主机取卡纸或修改设备设置。",
                           info->pPrinterName ? info->pPrinterName : L"共享打印机",
                           host, host);
        }
    } else if (port_kind == DEVICE_PORT_NETWORK) {
        ++context->remote_printers;
    }

    if (announce && device_text[0] != L'\0') {
        ++context->printers_needing_attention;
        repair_summary(context, L"%s：%s",
                       info->pPrinterName ? info->pPrinterName : L"未知打印机",
                       device_text);
    }

    if (!shared && info->cJobs > 0 &&
        (port_kind == DEVICE_PORT_USB || port_kind == DEVICE_PORT_LOCAL)) {
        report_local_jobs(context, info->pPrinterName, announce);
    }
}

DWORD repair_print_diagnose(RepairContext *context, int *responsive, int announce)
{
    PRINTER_INFO_2W *printers = NULL;
    DWORD needed = 0;
    DWORD returned = 0;
    DWORD error = ERROR_SUCCESS;
    DWORD flags = PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS;
    DWORD i;
    int attempt;

    if (responsive == NULL) {
        return ERROR_INVALID_PARAMETER;
    }
    *responsive = 0;

    if (!EnumPrintersW(flags, NULL, 2, NULL, 0, &needed, &returned)) {
        error = GetLastError();
        if (error != ERROR_INSUFFICIENT_BUFFER || needed == 0) {
            repair_log(context, L"EnumPrinters size query failed: %lu", error);
            return error;
        }
    }

    for (attempt = 0; attempt < 3; ++attempt) {
        DWORD allocated = needed + 4096;
        if (printers != NULL) {
            HeapFree(GetProcessHeap(), 0, printers);
        }
        printers = (PRINTER_INFO_2W *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                                                allocated);
        if (printers == NULL) {
            return ERROR_OUTOFMEMORY;
        }
        needed = allocated;
        if (EnumPrintersW(flags, NULL, 2, (LPBYTE)printers, allocated,
                          &needed, &returned)) {
            break;
        }
        error = GetLastError();
        if (error != ERROR_INSUFFICIENT_BUFFER) {
            repair_log(context, L"EnumPrinters failed: %lu", error);
            HeapFree(GetProcessHeap(), 0, printers);
            return error;
        }
    }

    if (attempt == 3) {
        repair_log(context, L"EnumPrinters repeatedly required a larger buffer");
        HeapFree(GetProcessHeap(), 0, printers);
        return ERROR_INSUFFICIENT_BUFFER;
    }

    *responsive = 1;
    context->printer_count = 0;
    context->printer_list_truncated = 0;
    repair_log(context, L"Spooler enumeration succeeded; printer count: %lu", returned);
    if (returned == 0 && announce) {
        repair_summary(context, L"本机没有枚举到已安装的打印机；请先添加打印机或联系 IT。");
    }

    for (i = 0; i < returned; ++i) {
        report_printer_state(context, &printers[i], announce);
    }

    if (announce && context->printer_list_truncated) {
        repair_summary(context, L"打印机数量较多，下方选择列表只显示前 %d 台；未列出的打印机仍已写入日志。",
                       REPAIR_MAX_PRINTERS);
    }

    HeapFree(GetProcessHeap(), 0, printers);
    return ERROR_SUCCESS;
}

void repair_print_log_usb_devices(RepairContext *context)
{
    HDEVINFO devices;
    SP_DEVICE_INTERFACE_DATA interface_data;
    DWORD index;
    DWORD device_count = 0;

    if (context == NULL || context->device_guid_attempted) {
        return;
    }
    context->device_guid_attempted = 1;
    devices = SetupDiGetClassDevsW(&GUID_DEVINTERFACE_USBPRINT_DIAG, NULL, NULL,
                                   DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices == INVALID_HANDLE_VALUE) {
        repair_log(context, L"USB printer enumeration unavailable: %lu", GetLastError());
        return;
    }

    ZeroMemory(&interface_data, sizeof(interface_data));
    interface_data.cbSize = sizeof(interface_data);
    for (index = 0; SetupDiEnumDeviceInterfaces(devices, NULL,
             &GUID_DEVINTERFACE_USBPRINT_DIAG, index, &interface_data); ++index) {
        DWORD needed = 0;
        SP_DEVICE_INTERFACE_DETAIL_DATA_W *detail = NULL;
        SP_DEVINFO_DATA device_info;
        wchar_t buffer[1024];
        DWORD type = 0;

        SetupDiGetDeviceInterfaceDetailW(devices, &interface_data, NULL, 0,
                                         &needed, NULL);
        if (needed == 0) {
            continue;
        }
        detail = (SP_DEVICE_INTERFACE_DETAIL_DATA_W *)HeapAlloc(
            GetProcessHeap(), HEAP_ZERO_MEMORY, needed);
        if (detail == NULL) {
            break;
        }
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        ZeroMemory(&device_info, sizeof(device_info));
        device_info.cbSize = sizeof(device_info);

        if (SetupDiGetDeviceInterfaceDetailW(devices, &interface_data, detail,
                                             needed, NULL, &device_info)) {
            repair_log(context, L"USB printer interface: %s", detail->DevicePath);
            ZeroMemory(buffer, sizeof(buffer));
            if (SetupDiGetDeviceRegistryPropertyW(
                    devices, &device_info, SPDRP_FRIENDLYNAME, &type,
                    (LPBYTE)buffer, sizeof(buffer), NULL)) {
                buffer[1023] = L'\0';
                repair_log(context, L"USB printer friendly name: %s", buffer);
            }
            ZeroMemory(buffer, sizeof(buffer));
            if (SetupDiGetDeviceRegistryPropertyW(
                    devices, &device_info, SPDRP_DEVICEDESC, &type,
                    (LPBYTE)buffer, sizeof(buffer), NULL)) {
                buffer[1023] = L'\0';
                repair_log(context, L"USB printer device description: %s", buffer);
            }
            ZeroMemory(buffer, sizeof(buffer));
            if (SetupDiGetDeviceRegistryPropertyW(
                    devices, &device_info, SPDRP_HARDWAREID, &type,
                    (LPBYTE)buffer, sizeof(buffer), NULL)) {
                buffer[1023] = L'\0';
                repair_log(context, L"USB printer hardware IDs: %s", buffer);
            }
            ++device_count;
        }
        HeapFree(GetProcessHeap(), 0, detail);
    }

    context->device_guid_count = (int)device_count;
    repair_log(context, L"USB printer device interfaces found: %lu", device_count);
    if (device_count > 0) {
        repair_summary(context, L"检测到 %lu 个 USB 打印设备接口；设备描述和硬件 ID 已写入日志。若无法确定型号，请把日志交给 IT。",
                       device_count);
    }
    SetupDiDestroyDeviceInfoList(devices);
}

DWORD repair_print_spool_directory(wchar_t *directory, size_t cch)
{
    wchar_t windows[MAX_PATH];
    UINT length;

    if (directory == NULL || cch == 0) {
        return ERROR_INVALID_PARAMETER;
    }
    length = GetWindowsDirectoryW(windows, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return GetLastError();
    }
    if (_snwprintf(directory, cch, L"%s\\System32\\spool\\PRINTERS", windows) < 0) {
        return ERROR_INSUFFICIENT_BUFFER;
    }
    return ERROR_SUCCESS;
}

DWORD repair_print_configured_spool_directory(wchar_t *directory, size_t cch)
{
    HKEY key;
    DWORD type = 0;
    DWORD bytes = (DWORD)(cch * sizeof(wchar_t));
    DWORD error;

    if (directory == NULL || cch == 0) {
        return ERROR_INVALID_PARAMETER;
    }
    directory[0] = L'\0';

    error = RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                          L"SYSTEM\\CurrentControlSet\\Control\\Print\\Printers",
                          0, KEY_QUERY_VALUE | KEY_WOW64_64KEY, &key);
    if (error != ERROR_SUCCESS) {
        return error;
    }
    error = RegQueryValueExW(key, L"DefaultSpoolDirectory", NULL, &type,
                             (LPBYTE)directory, &bytes);
    RegCloseKey(key);

    if (error != ERROR_SUCCESS) {
        return error;
    }
    if (type != REG_SZ && type != REG_EXPAND_SZ) {
        return ERROR_INVALID_DATA;
    }
    if (bytes > cch * sizeof(wchar_t)) {
        return ERROR_MORE_DATA;
    }
    directory[bytes / sizeof(wchar_t) < cch ? bytes / sizeof(wchar_t) : cch - 1] = L'\0';
    if (type == REG_EXPAND_SZ) {
        wchar_t expanded[REPAIR_PATH_CCH];
        DWORD length = ExpandEnvironmentStringsW(directory, expanded,
                                                 REPAIR_PATH_CCH);
        if (length == 0 || length > REPAIR_PATH_CCH) {
            return ERROR_INVALID_DATA;
        }
        wcsncpy(directory, expanded, cch - 1);
        directory[cch - 1] = L'\0';
    }
    return ERROR_SUCCESS;
}

DWORD repair_print_queue_files(const wchar_t *directory, int *present,
                               unsigned long *count)
{
    WIN32_FIND_DATAW data;
    HANDLE find;
    wchar_t pattern[REPAIR_PATH_CCH];
    size_t length;
    unsigned long files = 0;

    if (directory == NULL || present == NULL) {
        return ERROR_INVALID_PARAMETER;
    }
    *present = 0;
    if (count != NULL) {
        *count = 0;
    }

    length = wcslen(directory);
    if (length + 3 >= REPAIR_PATH_CCH) {
        return ERROR_INSUFFICIENT_BUFFER;
    }
    _snwprintf(pattern, REPAIR_PATH_CCH, L"%s\\*", directory);

    find = FindFirstFileW(pattern, &data);
    if (find == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) {
            return ERROR_SUCCESS;
        }
        return error;
    }

    do {
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
            repair_policy_is_queue_file(data.cFileName)) {
            ++files;
        }
    } while (FindNextFileW(find, &data));

    if (GetLastError() != ERROR_NO_MORE_FILES) {
        DWORD error = GetLastError();
        FindClose(find);
        return error;
    }
    FindClose(find);

    *present = files > 0;
    if (count != NULL) {
        *count = files;
    }
    return ERROR_SUCCESS;
}

DWORD repair_print_clear_files(RepairContext *context,
                               const wchar_t *directory,
                               unsigned long *deleted,
                               unsigned long *failed)
{
    WIN32_FIND_DATAW data;
    HANDLE find;
    wchar_t pattern[REPAIR_PATH_CCH];
    wchar_t path[REPAIR_PATH_CCH];
    unsigned long deleted_count = 0;
    unsigned long failed_count = 0;
    DWORD first_error = ERROR_SUCCESS;
    DWORD enumeration_error = ERROR_SUCCESS;

    if (context == NULL || directory == NULL) {
        return ERROR_INVALID_PARAMETER;
    }
    if (deleted != NULL) {
        *deleted = 0;
    }
    if (failed != NULL) {
        *failed = 0;
    }

    _snwprintf(pattern, REPAIR_PATH_CCH, L"%s\\*", directory);
    find = FindFirstFileW(pattern, &data);
    if (find == INVALID_HANDLE_VALUE) {
        return GetLastError();
    }

    do {
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
            repair_policy_is_queue_file(data.cFileName)) {
            if (_snwprintf(path, REPAIR_PATH_CCH, L"%s\\%s",
                           directory, data.cFileName) < 0) {
                ++failed_count;
                if (first_error == ERROR_SUCCESS) {
                    first_error = ERROR_INSUFFICIENT_BUFFER;
                }
                continue;
            }
            SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
            if (DeleteFileW(path)) {
                ++deleted_count;
                repair_log(context, L"Deleted queued spool file: %s", data.cFileName);
            } else {
                DWORD error = GetLastError();
                ++failed_count;
                if (first_error == ERROR_SUCCESS) {
                    first_error = error;
                }
                repair_log(context, L"Could not delete %s: %lu",
                           data.cFileName, error);
            }
        }
    } while (FindNextFileW(find, &data));

    if (GetLastError() != ERROR_NO_MORE_FILES) {
        enumeration_error = GetLastError();
        repair_log(context, L"Queue directory enumeration stopped early: %lu",
                   enumeration_error);
    }
    FindClose(find);
    if (deleted != NULL) {
        *deleted = deleted_count;
    }
    if (failed != NULL) {
        *failed = failed_count;
    }

    repair_log(context, L"Queue cleanup: deleted=%lu failed=%lu first_error=%lu enumeration_error=%lu",
               deleted_count, failed_count, first_error, enumeration_error);
    if (enumeration_error != ERROR_SUCCESS) {
        return enumeration_error;
    }
    if (failed_count > 0) {
        return first_error != ERROR_SUCCESS ? first_error : ERROR_ACCESS_DENIED;
    }
    return ERROR_SUCCESS;
}
