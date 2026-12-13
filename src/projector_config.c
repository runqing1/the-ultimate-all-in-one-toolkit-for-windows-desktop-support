#include "projector_config.h"

#include "repair_log.h"

/* 从 EXE 同目录读取运维者维护的投影仪档案；缺失时仍允许通用检测。 */
PrjConfigLoadResult projector_config_load(PrjConfig *config,
                                          RepairContext *log)
{
    wchar_t path[REPAIR_PATH_CCH] = {0};
    wchar_t *text = NULL;
    HANDLE file;
    LARGE_INTEGER size;
    DWORD bytes, read;
    int ok = 0;

    if (config == NULL) return PRJ_CONFIG_LOAD_FAILED;
    prj_config_init(config);
    if (GetModuleFileNameW(NULL, path, REPAIR_PATH_CCH) == 0)
        return PRJ_CONFIG_LOAD_FAILED;
    path[REPAIR_PATH_CCH - 1] = L'\0';
    {
        wchar_t *slash = wcsrchr(path, L'\\');
        if (slash != NULL) slash[1] = L'\0';
        wcsncat(path, L"projector-targets.ini",
                REPAIR_PATH_CCH - wcslen(path) - 1);
    }
    file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        repair_log(log, L"Projector config not found: %ls", path);
        return GetLastError() == ERROR_FILE_NOT_FOUND
                   ? PRJ_CONFIG_LOAD_MISSING : PRJ_CONFIG_LOAD_FAILED;
    }
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 ||
        size.QuadPart > 1024 * 1024) {
        CloseHandle(file);
        return PRJ_CONFIG_LOAD_FAILED;
    }
    bytes = (DWORD)size.QuadPart;
    text = (wchar_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                                (bytes + 3) * sizeof(char) + sizeof(wchar_t));
    if (text == NULL) {
        CloseHandle(file);
        return PRJ_CONFIG_LOAD_FAILED;
    }
    if (!ReadFile(file, text, bytes, &read, NULL) || read != bytes) {
        CloseHandle(file);
        HeapFree(GetProcessHeap(), 0, text);
        return PRJ_CONFIG_LOAD_FAILED;
    }
    CloseHandle(file);

    if (bytes >= 2 && ((unsigned char *)text)[0] == 0xFF &&
        ((unsigned char *)text)[1] == 0xFE) {
        size_t chars = (bytes - 2) / sizeof(wchar_t);
        wchar_t *wide = (wchar_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                                              (chars + 1) * sizeof(wchar_t));
        if (wide != NULL) {
            CopyMemory(wide, (unsigned char *)text + 2, chars * sizeof(wchar_t));
            wide[chars] = L'\0';
            HeapFree(GetProcessHeap(), 0, text);
            text = wide;
        }
    } else {
        const char *source = (char *)text;
        int source_bytes = (int)bytes;
        wchar_t *wide = (wchar_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                                             (bytes + 1) * sizeof(wchar_t));
        int converted = 0;
        if (wide != NULL) {
            if (bytes >= 3 && (unsigned char)source[0] == 0xEF &&
                (unsigned char)source[1] == 0xBB &&
                (unsigned char)source[2] == 0xBF) {
                source += 3;
                source_bytes -= 3;
            }
            converted = MultiByteToWideChar(CP_UTF8, 0, source, source_bytes,
                                             wide, (int)bytes);
            if (converted <= 0)
                converted = MultiByteToWideChar(CP_ACP, 0, source, source_bytes,
                                                wide, (int)bytes);
            wide[converted > 0 ? converted : 0] = L'\0';
        }
        HeapFree(GetProcessHeap(), 0, text);
        text = wide;
    }

    if (text != NULL) {
        ok = prj_config_parse_ini(text, config);
        repair_log(log, L"Projector config loaded: %ls profiles=%d errors=%d",
                   path, config->count, config->error_count);
        HeapFree(GetProcessHeap(), 0, text);
    }
    return ok ? PRJ_CONFIG_LOAD_OK : PRJ_CONFIG_LOAD_FAILED;
}
