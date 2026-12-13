#ifndef PRINTER_REPAIR_LOG_H
#define PRINTER_REPAIR_LOG_H

#include "repair.h"

void repair_log_begin(RepairContext *context);
void repair_log_begin_existing(RepairContext *context, const wchar_t *path);
void repair_log_end(RepairContext *context);
void repair_log(RepairContext *context, const wchar_t *format, ...);
void repair_progress(RepairContext *context, const wchar_t *format, ...);
void repair_summary(RepairContext *context, const wchar_t *format, ...);
void repair_summary_free(RepairContext *context);

#endif
