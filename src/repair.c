#include "repair.h"
#include "repair_log.h"
#include "repair_services.h"
#include "repair_print.h"
#include "repair_policy.h"

#include <shellapi.h>
#include <lmerr.h>

void repair_context_init(RepairContext *context)
{
    if (context != NULL) {
        ZeroMemory(context, sizeof(*context));
    }
}

int repair_is_elevated(void)
{
    HANDLE token = NULL;
    TOKEN_ELEVATION elevation;
    DWORD size = sizeof(elevation);
    BOOL elevated = FALSE;

    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        if (GetTokenInformation(token, TokenElevation, &elevation,
                                sizeof(elevation), &size)) {
            elevated = elevation.TokenIsElevated;
        }
        CloseHandle(token);
    }
    return elevated ? 1 : 0;
}

void repair_format_error(DWORD error_code, wchar_t *buffer, size_t cch)
{
    DWORD length;

    if (buffer == NULL || cch == 0) {
        return;
    }
    buffer[0] = L'\0';
    length = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM |
                                FORMAT_MESSAGE_IGNORE_INSERTS,
                            NULL, error_code,
                            MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                            buffer, (DWORD)cch, NULL);
    if (length == 0) {
        _snwprintf(buffer, cch, L"Windows 错误码 %lu", error_code);
    } else {
        while (length > 0 &&
               (buffer[length - 1] == L'\r' || buffer[length - 1] == L'\n' ||
                buffer[length - 1] == L' ')) {
            buffer[--length] = L'\0';
        }
    }
}

static void report_error(RepairContext *context, const wchar_t *action,
                         DWORD error)
{
    wchar_t *detail = NULL;
    wchar_t fallback[256];
    DWORD length;

    length = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER |
                                FORMAT_MESSAGE_FROM_SYSTEM |
                                FORMAT_MESSAGE_IGNORE_INSERTS,
                            NULL, error,
                            MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                            (LPWSTR)&detail, 0, NULL);
    if (length == 0 || detail == NULL) {
        _snwprintf(fallback, 256, L"Windows 错误码 %lu", error);
        detail = fallback;
    }

    repair_log(context, L"%s failed: %lu (%s)", action, error, detail);
    repair_summary(context, L"%s失败（错误码 %lu）。", action, error);

    if (detail != fallback) {
        LocalFree(detail);
    }
}

static void inspect_service(RepairContext *context, const wchar_t *name)
{
    ServiceInfo info;
    DWORD error = repair_service_query(name, &info);
    if (error != ERROR_SUCCESS) {
        repair_log(context, L"Service query %s failed: %lu", name, error);
        return;
    }
    repair_log(context,
               L"Service %s: exists=%d state=%lu start_type=%lu exit=%lu specific=%lu",
               name, info.exists, info.state, info.start_type,
               info.win32_exit_code, info.service_exit_code);
    if (info.start_type == SERVICE_DISABLED) {
        repair_summary(context, L"服务 %s 已被禁用，程序不会自行修改启动类型；请联系 IT 检查。",
                       name);
    }
}

static int restart_server_if_safe(RepairContext *context, int server_was_running,
                                  int session_check_ok, int sessions)
{
    DWORD error;
    DWORD restore_error;
    ServiceRestoreList restore;

    ZeroMemory(&restore, sizeof(restore));

    if (server_was_running) {
        int fresh_sessions = 0;
        DWORD fresh_status = repair_server_has_sessions(&fresh_sessions);
        (void)session_check_ok;
        (void)sessions;
        if (fresh_status != NERR_Success) {
            repair_summary(context, L"停止 Server 前无法重新确认共享会话（错误码 %lu），已跳过 Server 重启。",
                           fresh_status);
            context->server_skipped = 1;
            return 0;
        }
        if (fresh_sessions) {
            repair_summary(context, L"停止 Server 前检测到其他用户正在访问共享，已跳过 Server 服务重启，以免中断他们的工作。");
            context->server_skipped = 1;
            return 0;
        }
    }

    repair_progress(context, server_was_running
                                ? L"正在重启 Server（共享服务）..."
                                : L"Server 当前未运行，正在尝试启动...");
    error = ERROR_SUCCESS;
    if (server_was_running) {
        error = repair_service_stop_tree(context, L"LanmanServer", &restore);
        if (error != ERROR_SUCCESS) {
            report_error(context, L"停止 Server 服务", error);
        }
    }

    restore_error = repair_service_start_and_restore(context, L"LanmanServer", &restore);
    if (restore_error != ERROR_SUCCESS) {
        report_error(context, L"启动 Server 服务", restore_error);
        context->server_failed = 1;
        return 0;
    }
    if (error != ERROR_SUCCESS) {
        context->server_failed = 1;
        repair_summary(context, L"Server 停止过程未完全成功，已尝试恢复其依赖服务；请查看日志。");
        return 0;
    }

    context->server_restarted = server_was_running;
    repair_log(context, L"Server start/restart completed; dependents tracked: %d",
               restore.count);
    return 1;
}

static int restart_spooler(RepairContext *context, ServiceRestoreList *restore)
{
    DWORD stop_error;
    DWORD start_error;
    ServiceInfo info;

    repair_progress(context, L"正在重启 Print Spooler（打印后台处理服务）...");

    stop_error = repair_service_stop_tree(context, L"Spooler", restore);
    if (stop_error != ERROR_SUCCESS) {
        report_error(context, L"停止 Print Spooler", stop_error);
        context->spooler_restart_incomplete = 1;
    }

    start_error = repair_service_start_and_restore(context, L"Spooler", restore);
    if (start_error != ERROR_SUCCESS) {
        report_error(context, L"启动 Print Spooler", start_error);
    }
    ZeroMemory(&info, sizeof(info));
    if (repair_service_query(L"Spooler", &info) == ERROR_SUCCESS) {
        return info.state == SERVICE_RUNNING || info.state == SERVICE_START_PENDING;
    }
    return 0;
}

static int perform_queue_cleanup(RepairContext *context, const wchar_t *directory)
{
    unsigned long deleted = 0;
    unsigned long failed = 0;
    DWORD error;
    ServiceRestoreList restore;

    if (context->confirm_queue_clear == NULL ||
        !context->confirm_queue_clear(context->user_data)) {
        ServiceRestoreList restore;
        ZeroMemory(&restore, sizeof(restore));
        repair_summary(context, L"已取消清理打印队列；尚未打印的任务仍保留。");
        repair_progress(context, L"正在重新启动 Print Spooler...");
        if (repair_service_start_and_restore(context, L"Spooler", &restore) !=
            ERROR_SUCCESS) {
            repair_summary(context, L"取消清理后，Print Spooler 仍未能启动；请联系 IT。");
        }
        return 0;
    }

    ZeroMemory(&restore, sizeof(restore));
    repair_progress(context, L"为清理卡住的任务，正在再次停止 Print Spooler...");
    error = repair_service_stop_tree(context, L"Spooler", &restore);
    if (error != ERROR_SUCCESS) {
        report_error(context, L"清理前停止 Print Spooler", error);
        repair_summary(context, L"无法安全停止打印服务，因此没有删除任何队列文件。请联系 IT。");
        context->queue_cleanup_incomplete = 1;
        repair_service_start_and_restore(context, L"Spooler", &restore);
        return 0;
    }

    repair_progress(context, L"正在删除后台队列中的 .SPL/.SHD 文件（不影响驱动和打印机配置）...");
    error = repair_print_clear_files(context, directory, &deleted, &failed);
    context->queue_cleared = deleted > 0;
    context->queue_delete_failed = failed > 0;
    if (error != ERROR_SUCCESS) {
        report_error(context, L"完整清理打印队列", error);
        context->queue_delete_failed = 1;
    }

    error = repair_service_start_and_restore(context, L"Spooler", &restore);
    if (error != ERROR_SUCCESS) {
        report_error(context, L"清理后启动 Print Spooler", error);
        return 0;
    }

    if (deleted > 0) {
        repair_summary(context, L"已取消并清理 %lu 个卡住的后台打印文件；这些任务需要重新打印。",
                       deleted);
    }
    if (failed > 0) {
        repair_summary(context, L"有 %lu 个队列文件未能删除（可能仍被占用或权限不足），请把日志交给 IT。",
                       failed);
    }
    return failed == 0;
}

int repair_run(RepairContext *context)
{
    ServiceInfo spooler_info;
    ServiceInfo server_info;
    ServiceRestoreList spooler_restore;
    RepairInputs inputs;
    RepairPlan plan;
    wchar_t directory[REPAIR_PATH_CCH] = {0};
    DWORD error;
    DWORD diagnose_error;
    int spooler_started;
    int spooler_stopped = 0;
    int spooler_responsive = 0;
    int queue_files_present = 0;
    unsigned long queue_file_count = 0;
    int directory_allowed = 0;
    int server_was_running;
    int session_check_ok = 0;
    int sessions = 0;
    DWORD session_status;
    PVOID wow64_cookie = NULL;
    HMODULE kernel32;
    typedef BOOL (WINAPI *DisableRedirectionFn)(PVOID *);
    typedef BOOL (WINAPI *RevertRedirectionFn)(PVOID);
    DisableRedirectionFn disable_redirection = NULL;
    RevertRedirectionFn revert_redirection = NULL;

    if (context == NULL) {
        return ERROR_INVALID_PARAMETER;
    }

    repair_log_begin(context);
    repair_progress(context, L"正在检查打印服务、共享会话和打印机状态...");

    if (!repair_is_elevated() && !repair_services_manageable()) {
        repair_summary(context, L"当前账号没有重启打印服务所需的权限。请关闭后重新双击，并在 UAC 窗口点击“是”；如仍失败，请联系 IT。");
        repair_log_end(context);
        return ERROR_ACCESS_DENIED;
    }

    inspect_service(context, L"Spooler");
    inspect_service(context, L"LanmanServer");
    repair_service_query(L"Spooler", &spooler_info);
    repair_service_query(L"LanmanServer", &server_info);
    server_was_running = server_info.exists &&
                         server_info.state == SERVICE_RUNNING;
    session_status = repair_server_has_sessions(&sessions);
    if (session_status == NERR_Success) {
        session_check_ok = 1;
    } else if (session_status == NERR_ServerNotStarted && !server_was_running) {
        session_check_ok = 1;
        sessions = 0;
    } else {
        repair_log(context, L"NetSessionEnum failed: %lu", session_status);
    }

    kernel32 = GetModuleHandleW(L"kernel32.dll");
    if (kernel32 != NULL) {
        disable_redirection = (DisableRedirectionFn)GetProcAddress(
            kernel32, "Wow64DisableWow64FsRedirection");
        revert_redirection = (RevertRedirectionFn)GetProcAddress(
            kernel32, "Wow64RevertWow64FsRedirection");
        if (disable_redirection != NULL && revert_redirection != NULL) {
            disable_redirection(&wow64_cookie);
        }
    }

    error = repair_print_spool_directory(directory, REPAIR_PATH_CCH);
    if (error == ERROR_SUCCESS) {
        wchar_t configured[REPAIR_PATH_CCH];
        wchar_t windows[MAX_PATH];
        DWORD configured_error = repair_print_configured_spool_directory(
            configured, REPAIR_PATH_CCH);

        if (configured_error == ERROR_SUCCESS && configured[0] != L'\0') {
            repair_log(context, L"Configured DefaultSpoolDirectory: %s", configured);
            if (_wcsicmp(configured, directory) != 0) {
                wcsncpy(directory, configured, REPAIR_PATH_CCH - 1);
                directory[REPAIR_PATH_CCH - 1] = L'\0';
            }
        } else {
            repair_log(context, L"DefaultSpoolDirectory not configured/readable: %lu",
                       configured_error);
        }

        if (GetWindowsDirectoryW(windows, MAX_PATH) > 0) {
            directory_allowed = repair_policy_spool_directory_allowed(directory, windows);
        }
        repair_log(context, L"Effective queue directory: %s; allowed=%d",
                   directory, directory_allowed);
    }

    diagnose_error = repair_print_diagnose(context, &spooler_responsive, 0);
    if (diagnose_error != ERROR_SUCCESS) {
        repair_log(context, L"Initial spooler diagnosis unavailable: %lu", diagnose_error);
    }

    if (directory[0] != L'\0') {
        error = repair_print_queue_files(directory, &queue_files_present,
                                         &queue_file_count);
        if (error != ERROR_SUCCESS) {
            repair_log(context, L"Queue file scan failed: %lu", error);
            queue_files_present = 0;
        } else {
            repair_log(context, L"Queue files before repair: %lu", queue_file_count);
        }
    }

    ZeroMemory(&spooler_restore, sizeof(spooler_restore));
    spooler_started = restart_spooler(context, &spooler_restore);
    ZeroMemory(&spooler_info, sizeof(spooler_info));
    error = repair_service_query(L"Spooler", &spooler_info);
    spooler_stopped = error == ERROR_SUCCESS &&
                      spooler_info.state == SERVICE_STOPPED;
    if (error != ERROR_SUCCESS) {
        repair_log(context, L"Post-restart Spooler state unknown: %lu; cleanup disabled",
                   error);
    }

    diagnose_error = repair_print_diagnose(context, &spooler_responsive, 0);
    if (diagnose_error != ERROR_SUCCESS) {
        repair_summary(context, L"打印服务已启动，但暂时无法读取打印机状态（错误码 %lu）。这不会触发删除队列；请把日志交给 IT。",
                       diagnose_error);
    }

    queue_files_present = 0;
    queue_file_count = 0;
    if (directory_allowed) {
        error = repair_print_queue_files(directory, &queue_files_present,
                                         &queue_file_count);
        if (error != ERROR_SUCCESS) {
            repair_log(context, L"Queue rescan failed: %lu", error);
            queue_files_present = 0;
        } else {
            repair_log(context, L"Queue files after restart: %lu", queue_file_count);
        }
    }

    ZeroMemory(&inputs, sizeof(inputs));
    inputs.spooler_stopped = spooler_stopped;
    inputs.queue_files_present = queue_files_present;
    inputs.server_running = server_was_running;
    inputs.session_check_ok = session_check_ok;
    inputs.shared_sessions_present = sessions;
    repair_policy_make_plan(&inputs, &plan);

    if ((plan.actions & PLAN_CLEAR_QUEUE) != 0) {
        if (!directory_allowed) {
            repair_summary(context, L"后台打印目录不是默认的系统目录。为避免误删，程序没有清理队列，请联系 IT。");
        } else {
            perform_queue_cleanup(context, directory);
            diagnose_error = repair_print_diagnose(context, &spooler_responsive, 0);
            if (diagnose_error != ERROR_SUCCESS) {
                spooler_responsive = 0;
            }
        }
    }

    if ((plan.actions & PLAN_RESTART_SERVER) != 0) {
        restart_server_if_safe(context, server_was_running,
                               session_check_ok, sessions);
    } else {
        repair_log(context, L"Server restart skipped by safety policy");
    }

    ZeroMemory(&spooler_info, sizeof(spooler_info));
    error = repair_service_query(L"Spooler", &spooler_info);
    spooler_started = error == ERROR_SUCCESS &&
                      spooler_info.state == SERVICE_RUNNING;
    spooler_stopped = error == ERROR_SUCCESS &&
                      spooler_info.state == SERVICE_STOPPED;
    if (error != ERROR_SUCCESS) {
        repair_log(context, L"Final Spooler state unknown: %lu", error);
    }
    repair_service_query(L"LanmanServer", &server_info);
    repair_print_log_usb_devices(context);
    diagnose_error = repair_print_diagnose(context, &spooler_responsive, 1);
    if (diagnose_error != ERROR_SUCCESS) {
        spooler_responsive = 0;
    }
    context->final_status_known = 1;
    context->repair_succeeded = spooler_started && spooler_responsive &&
                                !context->queue_delete_failed &&
                                !context->queue_cleanup_incomplete &&
                                !context->spooler_restart_incomplete &&
                                !context->server_failed &&
                                !context->dependent_restore_failed;

    if (context->repair_succeeded) {
        repair_summary(context, L"打印服务已恢复运行。请重新打印刚才的文档；若仍无法打印，请查看下方提示。");
    } else if (!spooler_started) {
        repair_summary(context, L"Print Spooler 仍未恢复。请把本窗口和日志交给 IT，不要反复强行重启电脑。");
    } else if (!spooler_responsive) {
        repair_summary(context, L"Print Spooler 已运行，但无法读取打印机列表，需要 IT 检查驱动或系统组件；队列文件未被擅自删除。");
    } else {
        repair_summary(context, L"Print Spooler 已运行，但 Server、依赖服务或队列清理仍有异常；请查看上方信息和日志。");
    }

    if (context->remote_printers > 0) {
        repair_log(context, L"Remote/shared/network printer entries observed: %d",
                   context->remote_printers);
        if (context->printer_count == 0) {
            repair_summary(context, L"检测到网络或共享打印机连接。请确认打印机电源、网络和共享主机是否开机；必要时在打印主机上运行本工具。");
        }
    }

    if (context->printers_needing_attention > 0) {
        repair_summary(context, L"以上设备提示需要人工检查。取卡纸前请先看打印机面板；大型商用设备的定影器等部位可能高温，请关机并等待冷却，不要强行拆机或抽纸。若问题反复，请把设备品牌型号和面板错误代码告诉 IT。");
    }

    repair_log(context, L"Final: spooler_running=%d responsive=%d queue_cleared=%d delete_failed=%d server_restarted=%d server_skipped=%d",
               spooler_started, spooler_responsive, context->queue_cleared,
               context->queue_delete_failed, context->server_restarted,
               context->server_skipped);

    if (revert_redirection != NULL && wow64_cookie != NULL) {
        revert_redirection(wow64_cookie);
    }
    repair_log_end(context);
    return context->repair_succeeded ? ERROR_SUCCESS : ERROR_GEN_FAILURE;
}
