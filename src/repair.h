#ifndef PRINTER_REPAIR_ENGINE_H
#define PRINTER_REPAIR_ENGINE_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdio.h>

#define REPAIR_PATH_CCH 1024
#define REPAIR_SUMMARY_CCH 2048
#define REPAIR_PRINTER_CCH 256
#define REPAIR_MAX_PRINTERS 32

typedef struct PrinterTarget {
    wchar_t name[REPAIR_PRINTER_CCH];
    wchar_t host[REPAIR_PRINTER_CCH];
    int shared;
    int local_device;
    unsigned int hints;
} PrinterTarget;

typedef struct RepairContext {
    wchar_t log_path[REPAIR_PATH_CCH];
    wchar_t *summary;
    size_t summary_cch;
    int summary_truncated;
    FILE *log_file;
    int log_fallback;
    int server_restarted;
    int server_skipped;
    int server_failed;
    int dependent_restore_failed;
    int queue_cleared;
    int queue_delete_failed;
    int queue_cleanup_incomplete;
    int spooler_restart_incomplete;
    int printers_needing_attention;
    int remote_printers;
    PrinterTarget printers[REPAIR_MAX_PRINTERS];
    int printer_count;
    int printer_list_truncated;
    int device_guid_attempted;
    int device_guid_count;
    int repair_succeeded;
    int final_status_known;

    void *user_data;
    void (*progress)(const wchar_t *message, void *user_data);
    int (*confirm_queue_clear)(void *user_data);
} RepairContext;

void repair_context_init(RepairContext *context);
int repair_run(RepairContext *context);
int repair_is_elevated(void);
void repair_format_error(DWORD error_code, wchar_t *buffer, size_t cch);

#endif
