#ifndef PRINTER_REPAIR_PRINT_H
#define PRINTER_REPAIR_PRINT_H

#include "repair.h"

DWORD repair_print_diagnose(RepairContext *context, int *responsive, int announce);
void repair_print_log_usb_devices(RepairContext *context);
DWORD repair_print_queue_files(const wchar_t *directory, int *present,
                               unsigned long *count);
DWORD repair_print_clear_files(RepairContext *context,
                               const wchar_t *directory,
                               unsigned long *deleted,
                               unsigned long *failed);
DWORD repair_print_spool_directory(wchar_t *directory, size_t cch);
DWORD repair_print_configured_spool_directory(wchar_t *directory, size_t cch);

#endif
