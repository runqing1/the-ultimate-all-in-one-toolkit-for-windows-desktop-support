#ifndef PRINTER_REPAIR_SERVICES_H
#define PRINTER_REPAIR_SERVICES_H

#include "repair.h"

#define REPAIR_MAX_DEPENDENTS 24
#define REPAIR_SERVICE_NAME_CCH 256

typedef struct ServiceRestoreList {
    wchar_t names[REPAIR_MAX_DEPENDENTS][REPAIR_SERVICE_NAME_CCH];
    int count;
} ServiceRestoreList;

typedef struct ServiceInfo {
    DWORD state;
    DWORD start_type;
    DWORD win32_exit_code;
    DWORD service_exit_code;
    int exists;
} ServiceInfo;

int repair_services_manageable(void);
DWORD repair_service_query(const wchar_t *name, ServiceInfo *info);
DWORD repair_service_stop_tree(RepairContext *context, const wchar_t *name,
                               ServiceRestoreList *restore);
DWORD repair_service_start_and_restore(RepairContext *context,
                                       const wchar_t *name,
                                       ServiceRestoreList *restore);
DWORD repair_server_has_sessions(int *present);

#endif
