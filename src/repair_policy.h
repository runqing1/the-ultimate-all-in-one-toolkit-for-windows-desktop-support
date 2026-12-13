#ifndef PRINTER_REPAIR_POLICY_H
#define PRINTER_REPAIR_POLICY_H

#include <stddef.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Pure safety decisions. This module has no Windows dependencies. */
typedef enum RepairPlanAction {
    PLAN_RESTART_SPOOLER = 1 << 0,
    PLAN_RESTART_SERVER  = 1 << 1,
    PLAN_CLEAR_QUEUE     = 1 << 2
} RepairPlanAction;

typedef struct RepairInputs {
    int spooler_stopped;
    int server_running;
    int shared_sessions_present;
    int session_check_ok;
    int queue_files_present;
} RepairInputs;

typedef struct RepairPlan {
    unsigned int actions;
    int clear_requires_confirmation;
} RepairPlan;

#ifdef _WIN32
int repair_policy_is_queue_file(const wchar_t *name);
#else
int repair_policy_is_queue_file(const char *name);
#endif
int repair_policy_spool_directory_allowed(const wchar_t *directory,
                                          const wchar_t *windows_directory);
void repair_policy_make_plan(const RepairInputs *inputs, RepairPlan *plan);

#ifdef __cplusplus
}
#endif

#endif
