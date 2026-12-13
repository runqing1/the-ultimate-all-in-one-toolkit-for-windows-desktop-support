#include "network.h"
#include "repair_log.h"

#include <winsock2.h>
#include <iphlpapi.h>
#include <shellapi.h>
#include <stdio.h>

static void log_error(RepairContext *log, const wchar_t *action, DWORD error)
{
    repair_log(log, L"%s failed: %lu", action, error);
}

static DWORD run_process_wait(const wchar_t *file, const wchar_t *parameters,
                              DWORD timeout_ms)
{
    SHELLEXECUTEINFOW info;
    ZeroMemory(&info, sizeof(info));
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    info.lpFile = file;
    info.lpParameters = parameters;
    info.nShow = SW_HIDE;
    if (!ShellExecuteExW(&info)) return GetLastError();
    if (info.hProcess != NULL) {
        DWORD wait = WaitForSingleObject(info.hProcess, timeout_ms);
        DWORD exit_code = 0;
        if (wait != WAIT_OBJECT_0) {
            CloseHandle(info.hProcess);
            return ERROR_TIMEOUT;
        }
        if (!GetExitCodeProcess(info.hProcess, &exit_code) || exit_code != 0) {
            CloseHandle(info.hProcess);
            return ERROR_GEN_FAILURE;
        }
        CloseHandle(info.hProcess);
    }
    return NO_ERROR;
}

typedef BOOL (WINAPI *DnsFlushResolverCacheFn)(void);

static BOOL flush_dns_cache(void)
{
    HMODULE dnsapi = LoadLibraryW(L"dnsapi.dll");
    DnsFlushResolverCacheFn flush = NULL;
    BOOL ok = FALSE;
    if (dnsapi != NULL) {
        flush = (DnsFlushResolverCacheFn)(void *)GetProcAddress(
            dnsapi, "DnsFlushResolverCache");
        if (flush != NULL) ok = flush();
        FreeLibrary(dnsapi);
    }
    return ok;
}

static DWORD do_flush(NetworkReport *report, RepairContext *log)
{
    DWORD arp = FlushIpNetTable(report->if_index);
    BOOL dns = flush_dns_cache();
    repair_log(log, L"FlushIpNetTable(%lu)=%lu; DnsFlushResolverCache=%d",
               report->if_index, arp, dns);
    if (arp != NO_ERROR) log_error(log, L"FlushIpNetTable", arp);
    if (!dns) log_error(log, L"DnsFlushResolverCache", GetLastError());
    return arp == NO_ERROR && dns ? ERROR_SUCCESS : ERROR_GEN_FAILURE;
}

static int query_dhcp_enabled(ULONG if_index)
{
    ULONG size = 16 * 1024;
    IP_ADAPTER_ADDRESSES *addresses = NULL;
    DWORD result;
    int enabled = -1;
    int attempt;

    for (attempt = 0; attempt < 4; ++attempt) {
        addresses = (IP_ADAPTER_ADDRESSES *)HeapAlloc(GetProcessHeap(),
                                                       HEAP_ZERO_MEMORY, size);
        if (addresses == NULL) return -1;
        result = GetAdaptersAddresses(AF_INET, 0, NULL, addresses, &size);
        if (result != ERROR_BUFFER_OVERFLOW) break;
        HeapFree(GetProcessHeap(), 0, addresses);
        addresses = NULL;
        if (size == 0 || size > 16 * 1024 * 1024) return -1;
    }
    if (result == NO_ERROR && addresses != NULL) {
        IP_ADAPTER_ADDRESSES *adapter;
        for (adapter = addresses; adapter != NULL; adapter = adapter->Next) {
            if (adapter->IfIndex == if_index) {
                enabled = adapter->Dhcpv4Enabled ? 1 : 0;
                break;
            }
        }
    }
    if (addresses != NULL) HeapFree(GetProcessHeap(), 0, addresses);
    return enabled;
}

static DWORD do_dhcp(NetworkReport *report, RepairContext *log)
{
    ULONG size = 0;
    IP_INTERFACE_INFO *interfaces = NULL;
    DWORD result;
    int found = 0;
    int dhcp_state;
    int i;

    dhcp_state = query_dhcp_enabled(report->if_index);
    repair_log(log, L"DHCP state recheck if=%lu state=%d",
               report->if_index, dhcp_state);
    if (dhcp_state >= 0) report->dhcp_enabled = dhcp_state;
    if (dhcp_state != 1) {
        repair_log(log, L"DHCP state not confirmed as enabled (state=%d); renew skipped",
                   dhcp_state);
        return ERROR_NOT_SUPPORTED;
    }
    result = GetInterfaceInfo(NULL, &size);
    if (result == NO_ERROR && size == 0) return ERROR_NOT_FOUND;
    if (result != ERROR_INSUFFICIENT_BUFFER || size == 0) {
        return result == NO_ERROR ? ERROR_NOT_FOUND : result;
    }
    interfaces = (IP_INTERFACE_INFO *)HeapAlloc(GetProcessHeap(), 0, size);
    if (interfaces == NULL) return ERROR_OUTOFMEMORY;
    result = GetInterfaceInfo(interfaces, &size);
    if (result != NO_ERROR) {
        HeapFree(GetProcessHeap(), 0, interfaces);
        return result;
    }
    for (i = 0; i < interfaces->NumAdapters; ++i) {
        IP_ADAPTER_INDEX_MAP *map = &interfaces->Adapter[i];
        if (map->Index != report->if_index) continue;
        found = 1;
        repair_log(log, L"DHCP release/renew on %s index=%lu", map->Name, map->Index);
        result = IpReleaseAddress(map);
        repair_log(log, L"IpReleaseAddress result=%lu", result);
        if (result != NO_ERROR && result != ERROR_ADDRESS_NOT_ASSOCIATED &&
            result != ERROR_SERVICE_NOT_ACTIVE) {
            HeapFree(GetProcessHeap(), 0, interfaces);
            return result;
        }
        result = IpRenewAddress(map);
        repair_log(log, L"IpRenewAddress result=%lu", result);
        break;
    }
    HeapFree(GetProcessHeap(), 0, interfaces);
    return found ? result : ERROR_NOT_FOUND;
}

static DWORD set_adapter_admin(ULONG index, DWORD status)
{
    MIB_IFROW row;
    ZeroMemory(&row, sizeof(row));
    row.dwIndex = index;
    if (GetIfEntry(&row) != NO_ERROR) return GetLastError();
    row.dwAdminStatus = status;
    return SetIfEntry(&row);
}

static DWORD do_restart(NetworkReport *report, RepairContext *log)
{
    DWORD result;
    if (report->if_index == 0) return ERROR_INVALID_PARAMETER;
    repair_log(log, L"Disabling adapter index %lu", report->if_index);
    result = set_adapter_admin(report->if_index, IF_ADMIN_STATUS_DOWN);
    if (result != NO_ERROR) return result;
    Sleep(3000);
    repair_log(log, L"Enabling adapter index %lu", report->if_index);
    result = set_adapter_admin(report->if_index, IF_ADMIN_STATUS_UP);
    if (result != NO_ERROR) {
        Sleep(2000);
        result = set_adapter_admin(report->if_index, IF_ADMIN_STATUS_UP);
    }
    return result;
}

static DWORD do_winsock(RepairContext *log)
{
    DWORD result = run_process_wait(L"netsh.exe", L"winsock reset", 30000);
    repair_log(log, L"netsh winsock reset launch result=%lu", result);
    return result;
}

static int quote_argument(const wchar_t *input, wchar_t *output, size_t cch)
{
    size_t length = wcslen(input);
    size_t i;
    size_t used = 0;
    if (cch < length + 3) return 0;
    output[used++] = L'"';
    for (i = 0; i < length; ++i) {
        if (input[i] == L'"') return 0;
        output[used++] = input[i];
    }
    output[used++] = L'"';
    output[used] = L'\0';
    return 1;
}

static int run_helper(RepairContext *log, const wchar_t *action,
                      NetworkReport *report)
{
    wchar_t executable[REPAIR_PATH_CCH];
    wchar_t parameters[REPAIR_PATH_CCH * 2];
    wchar_t quoted_log[REPAIR_PATH_CCH];
    SHELLEXECUTEINFOW info;
    DWORD exit_code = ERROR_GEN_FAILURE;
    DWORD length;

    length = GetModuleFileNameW(NULL, executable, REPAIR_PATH_CCH);
    if (length == 0 || length >= REPAIR_PATH_CCH) return 0;
    if (!quote_argument(log->log_path, quoted_log, REPAIR_PATH_CCH)) return 0;
    _snwprintf(parameters, sizeof(parameters) / sizeof(parameters[0]),
               L"--net-helper %s %lu %s", action,
               report ? report->if_index : 0, quoted_log);
    parameters[sizeof(parameters) / sizeof(parameters[0]) - 1] = L'\0';

    ZeroMemory(&info, sizeof(info));
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    info.lpVerb = L"runas";
    info.lpFile = executable;
    info.lpParameters = parameters;
    info.nShow = SW_HIDE;
    if (!ShellExecuteExW(&info)) {
        log_error(log, L"Requesting administrator helper", GetLastError());
        return 0;
    }
    if (info.hProcess != NULL) {
        DWORD wait = WaitForSingleObject(info.hProcess, 120000);
        if (wait == WAIT_TIMEOUT) {
            repair_log(log, L"Helper action %s is still running; waiting to avoid concurrent repairs",
                       action);
            wait = WaitForSingleObject(info.hProcess, INFINITE);
        }
        if (wait == WAIT_OBJECT_0) {
            if (!GetExitCodeProcess(info.hProcess, &exit_code)) {
                exit_code = ERROR_GEN_FAILURE;
            }
        } else {
            exit_code = GetLastError();
        }
        CloseHandle(info.hProcess);
    }
    repair_log(log, L"Helper action %s exit=%lu", action, exit_code);
    return exit_code == ERROR_SUCCESS;
}

int network_repair_flush(NetworkReport *report, RepairContext *log)
{
    int ok;
    if (!repair_is_elevated()) {
        ok = run_helper(log, L"flush", report);
    } else {
        ok = do_flush(report, log) == ERROR_SUCCESS;
    }
    repair_summary(log, ok ? L"ARP/DNS 缓存刷新操作已完成。"
                           : L"ARP/DNS 缓存刷新未完全成功，详见日志。");
    return ok;
}

int network_repair_dhcp(NetworkReport *report, RepairContext *log)
{
    int ok;
    if (report && !report->dhcp_enabled) {
        repair_summary(log, L"当前不是 DHCP 自动获取地址，已跳过续订，未修改静态 IP。");
        return 0;
    }
    if (!repair_is_elevated()) {
        ok = run_helper(log, L"dhcp", report);
    } else {
        ok = do_dhcp(report, log) == NO_ERROR;
    }
    repair_summary(log, ok ? L"DHCP 续订完成，请重新诊断。"
                           : L"DHCP 续订失败或被跳过，详见日志；请勿盲目改成静态 IP。");
    return ok;
}

int network_repair_restart_adapter(NetworkReport *report, RepairContext *log)
{
    int ok;
    if (!report || report->if_index == 0) return 0;
    if (!repair_is_elevated()) {
        ok = run_helper(log, L"restart", report);
    } else {
        ok = do_restart(report, log) == NO_ERROR;
    }
    repair_summary(log, ok ? L"网卡已完成禁用/启用，请重新诊断。"
                           : L"网卡重启未成功或未能恢复启用，请在“网络连接”中检查网卡状态。");
    return ok;
}

int network_repair_winsock(RepairContext *log)
{
    int ok;
    if (!repair_is_elevated()) {
        ok = run_helper(log, L"winsock", NULL);
    } else {
        ok = do_winsock(log) == NO_ERROR;
    }
    repair_summary(log, ok ? L"高级网络重置已执行，通常需要重启电脑后生效。"
                           : L"高级网络重置未成功，详见日志。");
    return ok;
}

int network_helper_main(const wchar_t *action, ULONG if_index,
                        const wchar_t *log_path)
{
    RepairContext context;
    NetworkReport report;
    DWORD result = ERROR_INVALID_PARAMETER;

    repair_context_init(&context);
    network_report_init(&report);
    report.if_index = if_index;
    report.dhcp_enabled = -1;
    {
        wchar_t program_data[512] = {0};
        wchar_t temp_directory[512] = {0};
        GetEnvironmentVariableW(L"ProgramData", program_data, 512);
        GetTempPathW(512, temp_directory);
        if (net_helper_log_path_allowed(log_path, program_data, temp_directory)) {
            repair_log_begin_existing(&context, log_path);
        } else {
            repair_log_begin(&context);
            repair_log(&context,
                       L"Helper refused untrusted parent log path; using its own log");
        }
    }
    repair_log(&context, L"Elevated network helper action=%s index=%lu",
               action ? action : L"", if_index);

    if (action == NULL ||
        (wcscmp(action, L"flush") != 0 && wcscmp(action, L"dhcp") != 0 &&
         wcscmp(action, L"restart") != 0 && wcscmp(action, L"winsock") != 0)) {
        result = ERROR_INVALID_PARAMETER;
        repair_log(&context, L"Unknown or missing helper action");
    } else if (wcscmp(action, L"winsock") != 0 && if_index == 0) {
        result = ERROR_INVALID_PARAMETER;
        repair_log(&context, L"Interface index required for action %s", action);
    } else if (wcscmp(action, L"flush") == 0) {
        result = do_flush(&report, &context);
    } else if (wcscmp(action, L"dhcp") == 0) {
        result = do_dhcp(&report, &context);
    } else if (wcscmp(action, L"restart") == 0) {
        result = do_restart(&report, &context);
    } else if (wcscmp(action, L"winsock") == 0) {
        result = do_winsock(&context);
    }
    repair_log_end(&context);
    repair_summary_free(&context);
    return (int)result;
}
