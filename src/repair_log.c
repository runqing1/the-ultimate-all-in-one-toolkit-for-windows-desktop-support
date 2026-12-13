#include "repair_log.h"

#include <stdarg.h>
#include <stdlib.h>
#include <time.h>

static void log_v(RepairContext *context, const wchar_t *format, va_list args)
{
    wchar_t message[2048];
    SYSTEMTIME now;
    if (context == NULL || format == NULL) {
        return;
    }

    (void)_vsnwprintf(message, sizeof(message) / sizeof(message[0]) - 1,
                         format, args);
    message[sizeof(message) / sizeof(message[0]) - 1] = L'\0';

    GetLocalTime(&now);
    if (context->log_file != NULL) {
        fwprintf(context->log_file,
                 L"[%04u-%02u-%02u %02u:%02u:%02u.%03u] %s\n",
                 now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
                 now.wSecond, now.wMilliseconds, message);
        fflush(context->log_file);
    }
}

void repair_log_begin(RepairContext *context)
{
    wchar_t program_data[MAX_PATH] = {0};
    wchar_t directory[MAX_PATH] = {0};
    wchar_t temporary[MAX_PATH] = {0};
    wchar_t computer[MAX_PATH + 1];
    wchar_t user[256];
    DWORD size;
    SYSTEMTIME now;
    FILE *file = NULL;

    if (context == NULL) {
        return;
    }

    context->log_path[0] = L'\0';
    {
        DWORD length = GetEnvironmentVariableW(L"ProgramData", program_data, MAX_PATH);
        if (length > 0 && length < MAX_PATH) {
            program_data[length] = L'\0';
            int base_length = _snwprintf(directory, MAX_PATH,
                                         L"%s\\PrinterRepair", program_data);
            if (base_length > 0 && base_length < MAX_PATH &&
                (CreateDirectoryW(directory, NULL) ||
                 GetLastError() == ERROR_ALREADY_EXISTS)) {
                int logs_length = _snwprintf(directory, MAX_PATH,
                                             L"%s\\PrinterRepair\\Logs",
                                             program_data);
                if (logs_length > 0 && logs_length < MAX_PATH) {
                    CreateDirectoryW(directory, NULL);
                } else {
                    directory[0] = L'\0';
                }
            }
        }
    }

    GetLocalTime(&now);
    if (context->log_path[0] == L'\0') {
        if (program_data[0] != L'\0') {
            _snwprintf(context->log_path, REPAIR_PATH_CCH,
                       L"%s\\PrinterRepair\\Logs\\repair_%04u%02u%02u_%02u%02u%02u_%lu.log",
                       program_data, now.wYear, now.wMonth, now.wDay, now.wHour,
                       now.wMinute, now.wSecond, GetCurrentProcessId());
            file = _wfopen(context->log_path, L"a+, ccs=UTF-8");
        }
    }

    if (file == NULL) {
        context->log_fallback = 1;
        DWORD temp_length;
        temporary[0] = L'\0';
        temp_length = GetTempPathW(MAX_PATH, temporary);
        if (temp_length == 0 || temp_length >= MAX_PATH) {
            temporary[0] = L'\0';
        }
        _snwprintf(context->log_path, REPAIR_PATH_CCH,
                   L"%sPrinterRepair_%04u%02u%02u_%02u%02u%02u_%lu.log",
                   temporary, now.wYear, now.wMonth, now.wDay, now.wHour,
                   now.wMinute, now.wSecond, GetCurrentProcessId());
        file = _wfopen(context->log_path, L"a+, ccs=UTF-8");
    }

    context->log_file = file;
    if (file == NULL) {
        context->log_path[0] = L'\0';
        return;
    }

    computer[0] = L'\0';
    size = sizeof(computer) / sizeof(computer[0]);
    if (!GetComputerNameW(computer, &size)) {
        wcscpy(computer, L"unknown");
    }
    user[0] = L'\0';
    size = sizeof(user) / sizeof(user[0]);
    if (!GetUserNameW(user, &size)) {
        wcscpy(user, L"unknown");
    }

    fputws(L"\xFEFF", file);
    repair_log(context, L"==== IT Desktop Toolbox task started ====");
    repair_log(context, L"Version: 2.0; computer: %s; user: %s; elevated: %d",
               computer, user, repair_is_elevated());
}

void repair_log_begin_existing(RepairContext *context, const wchar_t *path)
{
    if (context == NULL || path == NULL || path[0] == L'\0' ||
        wcslen(path) >= REPAIR_PATH_CCH) {
        repair_log_begin(context);
        return;
    }
    wcsncpy(context->log_path, path, REPAIR_PATH_CCH - 1);
    context->log_path[REPAIR_PATH_CCH - 1] = L'\0';
    context->log_file = _wfopen(path, L"a+, ccs=UTF-8");
    if (context->log_file == NULL) {
        repair_log_begin(context);
        return;
    }
    repair_log(context, L"==== Elevated helper appended to existing log ====");
}

void repair_log_end(RepairContext *context)
{
    if (context == NULL) {
        return;
    }
    repair_log(context, L"==== IT Desktop Toolbox task finished ====");
    if (context->log_file != NULL) {
        fclose(context->log_file);
        context->log_file = NULL;
    }
}

void repair_log(RepairContext *context, const wchar_t *format, ...)
{
    va_list args;
    va_start(args, format);
    log_v(context, format, args);
    va_end(args);
}

void repair_progress(RepairContext *context, const wchar_t *format, ...)
{
    wchar_t message[1024];
    va_list args;

    if (context == NULL || format == NULL) {
        return;
    }

    va_start(args, format);
    _vsnwprintf(message, sizeof(message) / sizeof(message[0]) - 1, format, args);
    va_end(args);
    message[sizeof(message) / sizeof(message[0]) - 1] = L'\0';

    repair_log(context, L"%s", message);
    if (context->progress != NULL) {
        context->progress(message, context->user_data);
    }
}

void repair_summary(RepairContext *context, const wchar_t *format, ...)
{
    wchar_t message[2048];
    va_list args;
    size_t used;
    size_t message_length;
    size_t required;

    if (context == NULL || format == NULL) {
        return;
    }

    va_start(args, format);
    _vsnwprintf(message, sizeof(message) / sizeof(message[0]) - 1, format, args);
    va_end(args);
    message[sizeof(message) / sizeof(message[0]) - 1] = L'\0';
    repair_log(context, L"SUMMARY: %s", message);

    if (context->summary == NULL || context->summary_cch == 0) {
        context->summary_cch = REPAIR_SUMMARY_CCH;
        context->summary = (wchar_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                                                context->summary_cch * sizeof(wchar_t));
        if (context->summary == NULL) {
            context->summary_cch = 0;
            context->summary_truncated = 1;
            return;
        }
    }

    used = wcslen(context->summary);
    message_length = wcslen(message);
    required = used + message_length + 3;
    if (required > context->summary_cch) {
        size_t capacity = context->summary_cch;
        wchar_t *grown;
        while (capacity < required && capacity < 16 * 1024 * 1024) {
            capacity *= 2;
        }
        if (capacity < required) {
            context->summary_truncated = 1;
            return;
        }
        grown = (wchar_t *)HeapReAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                                       context->summary,
                                       capacity * sizeof(wchar_t));
        if (grown == NULL) {
            context->summary_truncated = 1;
            return;
        }
        context->summary = grown;
        context->summary_cch = capacity;
    }

    if (used > 0) {
        context->summary[used++] = L'\n';
    }
    wcsncpy(context->summary + used, message, context->summary_cch - used - 1);
    context->summary[context->summary_cch - 1] = L'\0';
}

void repair_summary_free(RepairContext *context)
{
    if (context == NULL) {
        return;
    }
    if (context->summary != NULL) {
        HeapFree(GetProcessHeap(), 0, context->summary);
    }
    context->summary = NULL;
    context->summary_cch = 0;
}
