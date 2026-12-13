#include "repair_services.h"
#include "repair_log.h"

#include <winsvc.h>
#include <lm.h>
#include <lmerr.h>

#define SERVICE_WAIT_TIMEOUT_MS 30000
#define SERVICE_POLL_MS 250

static SC_HANDLE open_scm(DWORD *error)
{
    SC_HANDLE scm = OpenSCManagerW(NULL, SERVICES_ACTIVE_DATABASEW,
                                   SC_MANAGER_CONNECT | SC_MANAGER_ENUMERATE_SERVICE);
    *error = scm == NULL ? GetLastError() : ERROR_SUCCESS;
    return scm;
}

int repair_services_manageable(void)
{
    SC_HANDLE scm = OpenSCManagerW(NULL, SERVICES_ACTIVE_DATABASEW,
                                   SC_MANAGER_CONNECT);
    SC_HANDLE service;
    DWORD last_error = ERROR_SUCCESS;

    if (scm == NULL) {
        return 0;
    }
    service = OpenServiceW(scm, L"Spooler",
                           SERVICE_QUERY_STATUS | SERVICE_START | SERVICE_STOP);
    if (service != NULL) {
        CloseServiceHandle(service);
        service = OpenServiceW(scm, L"LanmanServer",
                               SERVICE_QUERY_STATUS | SERVICE_START | SERVICE_STOP);
        if (service != NULL) {
            CloseServiceHandle(service);
            CloseServiceHandle(scm);
            return 1;
        }
        last_error = GetLastError();
    } else {
        last_error = GetLastError();
    }
    CloseServiceHandle(scm);
    (void)last_error;
    return 0;
}

DWORD repair_service_query(const wchar_t *name, ServiceInfo *info)
{
    SC_HANDLE scm;
    SC_HANDLE service;
    SERVICE_STATUS_PROCESS status;
    QUERY_SERVICE_CONFIGW *config = NULL;
    DWORD bytes_needed = 0;
    DWORD required = 0;
    DWORD error = ERROR_SUCCESS;

    if (name == NULL || info == NULL) {
        return ERROR_INVALID_PARAMETER;
    }
    ZeroMemory(info, sizeof(*info));

    scm = open_scm(&error);
    if (scm == NULL) {
        return error;
    }
    service = OpenServiceW(scm, name, SERVICE_QUERY_STATUS | SERVICE_QUERY_CONFIG);
    if (service == NULL) {
        error = GetLastError();
        CloseServiceHandle(scm);
        return error;
    }
    info->exists = 1;

    if (!QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO, (LPBYTE)&status,
                              sizeof(status), &bytes_needed)) {
        error = GetLastError();
        CloseServiceHandle(service);
        CloseServiceHandle(scm);
        return error;
    }
    info->state = status.dwCurrentState;
    info->win32_exit_code = status.dwWin32ExitCode;
    info->service_exit_code = status.dwServiceSpecificExitCode;

    if (!QueryServiceConfigW(service, NULL, 0, &required) &&
        GetLastError() == ERROR_INSUFFICIENT_BUFFER) {
        config = (QUERY_SERVICE_CONFIGW *)HeapAlloc(GetProcessHeap(), 0, required);
        if (config != NULL &&
            QueryServiceConfigW(service, config, required, &bytes_needed)) {
            info->start_type = config->dwStartType;
        }
    }
    if (config != NULL) {
        HeapFree(GetProcessHeap(), 0, config);
    }

    CloseServiceHandle(service);
    CloseServiceHandle(scm);
    return ERROR_SUCCESS;
}

static DWORD wait_for_state(SC_HANDLE service, DWORD desired_state,
                            DWORD pending_state, const wchar_t *name,
                            RepairContext *context)
{
    ULONGLONG started = GetTickCount64();
    SERVICE_STATUS_PROCESS status;
    DWORD bytes_needed;
    DWORD error;

    for (;;) {
        ZeroMemory(&status, sizeof(status));
        if (!QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO,
                                 (LPBYTE)&status, sizeof(status), &bytes_needed)) {
            error = GetLastError();
            repair_log(context, L"QueryServiceStatusEx(%s) failed: %lu", name, error);
            return error;
        }

        if (status.dwCurrentState == desired_state) {
            return ERROR_SUCCESS;
        }
        if (status.dwCurrentState == SERVICE_STOPPED &&
            desired_state == SERVICE_RUNNING) {
            if (status.dwWin32ExitCode != ERROR_SUCCESS) {
                repair_log(context, L"Service %s stopped with exit code %lu, specific %lu",
                           name, status.dwWin32ExitCode,
                           status.dwServiceSpecificExitCode);
                return status.dwWin32ExitCode;
            }
            return ERROR_SERVICE_NOT_ACTIVE;
        }
        if (GetTickCount64() - started > SERVICE_WAIT_TIMEOUT_MS) {
            repair_log(context, L"Timed out waiting for %s to reach state %lu; current %lu",
                       name, desired_state, status.dwCurrentState);
            return ERROR_TIMEOUT;
        }
        if (status.dwCurrentState != pending_state &&
            status.dwCurrentState != SERVICE_START_PENDING &&
            status.dwCurrentState != SERVICE_STOP_PENDING) {
            repair_log(context, L"Unexpected state for %s: %lu (wanted %lu)",
                       name, status.dwCurrentState, desired_state);
        }
        Sleep(SERVICE_POLL_MS);
    }
}

static int already_recorded(ServiceRestoreList *restore, const wchar_t *name)
{
    int i;
    for (i = 0; i < restore->count; ++i) {
        if (_wcsicmp(restore->names[i], name) == 0) {
            return 1;
        }
    }
    return 0;
}

static int record_restore(ServiceRestoreList *restore, const wchar_t *name)
{
    if (already_recorded(restore, name)) {
        return 1;
    }
    if (restore->count >= REPAIR_MAX_DEPENDENTS) {
        return 0;
    }
    wcsncpy(restore->names[restore->count], name,
            REPAIR_SERVICE_NAME_CCH - 1);
    restore->names[restore->count][REPAIR_SERVICE_NAME_CCH - 1] = L'\0';
    ++restore->count;
    return 1;
}

static DWORD stop_one(SC_HANDLE scm, const wchar_t *name,
                      RepairContext *context)
{
    SC_HANDLE service = OpenServiceW(scm, name,
                                     SERVICE_STOP | SERVICE_QUERY_STATUS);
    SERVICE_STATUS status;
    DWORD error;

    if (service == NULL) {
        error = GetLastError();
        if (error == ERROR_SERVICE_DOES_NOT_EXIST) {
            return ERROR_SUCCESS;
        }
        repair_log(context, L"OpenService(%s, stop) failed: %lu", name, error);
        return error;
    }

    if (QueryServiceStatus(service, &status)) {
        if (status.dwCurrentState == SERVICE_STOPPED) {
            CloseServiceHandle(service);
            return ERROR_SUCCESS;
        }
    }

    repair_progress(context, L"正在停止服务 %s ...", name);
    if (!ControlService(service, SERVICE_CONTROL_STOP, &status)) {
        error = GetLastError();
        if (error == ERROR_SERVICE_NOT_ACTIVE) {
            CloseServiceHandle(service);
            return ERROR_SUCCESS;
        }
        if (error != ERROR_SERVICE_CANNOT_ACCEPT_CTRL) {
            repair_log(context, L"ControlService(%s, stop) failed: %lu", name, error);
            CloseServiceHandle(service);
            return error;
        }
    }

    error = wait_for_state(service, SERVICE_STOPPED, SERVICE_STOP_PENDING,
                           name, context);
    CloseServiceHandle(service);
    if (error == ERROR_SERVICE_NOT_ACTIVE) {
        return ERROR_SUCCESS;
    }
    return error;
}

DWORD repair_service_stop_tree(RepairContext *context, const wchar_t *name,
                               ServiceRestoreList *restore)
{
    SC_HANDLE scm;
    SC_HANDLE service;
    ENUM_SERVICE_STATUSW *dependents = NULL;
    DWORD bytes_needed = 0;
    DWORD count = 0;
    DWORD i;
    DWORD error = ERROR_SUCCESS;
    DWORD result = ERROR_SUCCESS;

    if (name == NULL || restore == NULL) {
        return ERROR_INVALID_PARAMETER;
    }
    scm = open_scm(&error);
    if (scm == NULL) {
        return error;
    }
    service = OpenServiceW(scm, name,
                           SERVICE_STOP | SERVICE_QUERY_STATUS | SERVICE_ENUMERATE_DEPENDENTS);
    if (service == NULL) {
        error = GetLastError();
        CloseServiceHandle(scm);
        return error;
    }

    if (EnumDependentServicesW(service, SERVICE_ACTIVE, NULL, 0,
                               &bytes_needed, &count)) {
        count = 0;
    } else if (GetLastError() == ERROR_MORE_DATA) {
        dependents = (ENUM_SERVICE_STATUSW *)HeapAlloc(GetProcessHeap(), 0, bytes_needed);
        if (dependents != NULL &&
            EnumDependentServicesW(service, SERVICE_ACTIVE, dependents,
                                   bytes_needed, &bytes_needed, &count)) {
            for (i = 0; i < count; ++i) {
                if (dependents[i].lpServiceName != NULL &&
                    !record_restore(restore, dependents[i].lpServiceName)) {
                    repair_log(context, L"Too many dependents to track safely; aborting before stopping any service");
                    result = ERROR_TOO_MANY_NAMES;
                    break;
                }
            }
        } else {
            error = dependents == NULL ? ERROR_OUTOFMEMORY : GetLastError();
            repair_log(context, L"EnumDependentServices(%s) second call failed: %lu",
                       name, error);
            result = error;
        }
    } else {
        error = GetLastError();
        if (error != ERROR_SUCCESS) {
            repair_log(context, L"EnumDependentServices(%s) size query failed: %lu; aborting stop",
                       name, error);
            CloseServiceHandle(service);
            CloseServiceHandle(scm);
            return error;
        }
        count = 0;
    }

    /* Dependents are stopped before the service they depend on. */
    for (i = 0; i < count && result == ERROR_SUCCESS && dependents != NULL; ++i) {
        if (dependents[i].lpServiceName != NULL) {
            result = stop_one(scm, dependents[i].lpServiceName, context);
        }
    }
    if (result == ERROR_SUCCESS) {
        result = stop_one(scm, name, context);
    }

    if (dependents != NULL) {
        HeapFree(GetProcessHeap(), 0, dependents);
    }
    CloseServiceHandle(service);
    CloseServiceHandle(scm);
    return result;
}

static DWORD start_one(SC_HANDLE scm, const wchar_t *name,
                       RepairContext *context)
{
    SC_HANDLE service = OpenServiceW(scm, name,
                                     SERVICE_START | SERVICE_QUERY_STATUS);
    SERVICE_STATUS status;
    DWORD error;

    if (service == NULL) {
        error = GetLastError();
        repair_log(context, L"OpenService(%s, start) failed: %lu", name, error);
        return error;
    }

    if (QueryServiceStatus(service, &status)) {
        if (status.dwCurrentState == SERVICE_RUNNING) {
            CloseServiceHandle(service);
            return ERROR_SUCCESS;
        }
        if (status.dwCurrentState == SERVICE_STOP_PENDING) {
            DWORD wait_error = wait_for_state(service, SERVICE_STOPPED,
                                              SERVICE_STOP_PENDING, name, context);
            if (wait_error != ERROR_SUCCESS) {
                CloseServiceHandle(service);
                return wait_error;
            }
        }
    }

    repair_progress(context, L"正在启动服务 %s ...", name);
    if (!StartServiceW(service, 0, NULL)) {
        error = GetLastError();
        if (error == ERROR_SERVICE_ALREADY_RUNNING) {
            CloseServiceHandle(service);
            return ERROR_SUCCESS;
        }
        if (error == ERROR_SERVICE_DISABLED) {
            repair_log(context, L"Service %s is disabled; not changing startup type", name);
            CloseServiceHandle(service);
            return error;
        }
        repair_log(context, L"StartService(%s) failed: %lu", name, error);
        CloseServiceHandle(service);
        return error;
    }

    error = wait_for_state(service, SERVICE_RUNNING, SERVICE_START_PENDING,
                           name, context);
    CloseServiceHandle(service);
    return error;
}

DWORD repair_service_start_and_restore(RepairContext *context,
                                       const wchar_t *name,
                                       ServiceRestoreList *restore)
{
    SC_HANDLE scm;
    DWORD error;
    DWORD result;
    int i;

    if (name == NULL || restore == NULL) {
        return ERROR_INVALID_PARAMETER;
    }
    scm = open_scm(&error);
    if (scm == NULL) {
        return error;
    }

    result = start_one(scm, name, context);

    /* Dependents are restored independently; their failure is not a root-service failure. */
    for (i = restore->count - 1; i >= 0; --i) {
        DWORD restore_error = start_one(scm, restore->names[i], context);
        if (restore_error != ERROR_SUCCESS) {
            repair_summary(context, L"依赖服务 %s 未能自动恢复，错误码 %lu。",
                           restore->names[i], restore_error);
            if (context->dependent_restore_failed == 0) {
                context->dependent_restore_failed = 1;
            }
        }
    }

    CloseServiceHandle(scm);
    return result;
}

DWORD repair_server_has_sessions(int *present)
{
    SESSION_INFO_0 *sessions = NULL;
    DWORD entries = 0;
    DWORD total = 0;
    DWORD resume = 0;
    NET_API_STATUS status;

    if (present == NULL) {
        return ERROR_INVALID_PARAMETER;
    }
    *present = 0;

    do {
        status = NetSessionEnum(NULL, NULL, NULL, 0, (LPBYTE *)&sessions,
                                MAX_PREFERRED_LENGTH, &entries, &total, &resume);
        if (status == NERR_Success || status == ERROR_MORE_DATA) {
            if (entries > 0 || total > 0) {
                *present = 1;
            }
            if (sessions != NULL) {
                NetApiBufferFree(sessions);
                sessions = NULL;
            }
        }
    } while (status == ERROR_MORE_DATA);

    return status == NERR_Success ? ERROR_SUCCESS : status;
}
