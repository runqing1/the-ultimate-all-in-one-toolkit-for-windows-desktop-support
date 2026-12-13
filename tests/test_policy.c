#include "../src/repair_policy.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void expect_int(const char *name, int actual, int expected)
{
    if (actual != expected) {
        fprintf(stderr, "FAIL %s: got %d, expected %d\n", name, actual, expected);
        ++failures;
    } else {
        printf("PASS %s\n", name);
    }
}

static RepairInputs healthy_inputs(void)
{
    RepairInputs in;
    memset(&in, 0, sizeof(in));
    in.spooler_stopped = 0;
    in.server_running = 1;
    in.session_check_ok = 1;
    return in;
}

int main(void)
{
    RepairInputs in;
    RepairPlan plan;

    expect_int("SPL uppercase is a print spool file",
               repair_policy_is_queue_file("00001.SPL"), 1);
    expect_int("SHD lowercase is a shadow file",
               repair_policy_is_queue_file("00001.shd"), 1);
    expect_int("long queue filename",
               repair_policy_is_queue_file("job with spaces.SpL"), 1);
    expect_int("DLL is never deleted",
               repair_policy_is_queue_file("spoolsv.exe"), 0);
    expect_int("text file is never deleted",
               repair_policy_is_queue_file("README.txt"), 0);
    expect_int("name containing SPL is not enough",
               repair_policy_is_queue_file("SPL_backup.dll"), 0);
    expect_int("empty name rejected", repair_policy_is_queue_file(""), 0);
    expect_int("NULL name rejected", repair_policy_is_queue_file(NULL), 0);
    expect_int("trailing dot rejected", repair_policy_is_queue_file("job.SPL."), 0);

    in = healthy_inputs();
    repair_policy_make_plan(&in, &plan);
    expect_int("healthy spooler is not marked for forced queue cleanup",
               (plan.actions & PLAN_CLEAR_QUEUE) != 0, 0);
    expect_int("server restarts when no shared sessions exist",
               (plan.actions & PLAN_RESTART_SERVER) != 0, 1);

    in = healthy_inputs();
    in.shared_sessions_present = 1;
    repair_policy_make_plan(&in, &plan);
    expect_int("active file sessions skip server restart",
               (plan.actions & PLAN_RESTART_SERVER) != 0, 0);
    expect_int("spooler still repaired when server is skipped",
               (plan.actions & PLAN_RESTART_SPOOLER) != 0, 1);

    in = healthy_inputs();
    in.session_check_ok = 0;
    repair_policy_make_plan(&in, &plan);
    expect_int("unknown session state fails safe",
               (plan.actions & PLAN_RESTART_SERVER) != 0, 0);

    in = healthy_inputs();
    in.spooler_stopped = 1;
    in.queue_files_present = 1;
    repair_policy_make_plan(&in, &plan);
    expect_int("explicitly stopped spooler with queue files permits cleanup",
               (plan.actions & PLAN_CLEAR_QUEUE) != 0, 1);

    in = healthy_inputs();
    in.spooler_stopped = 0;
    in.queue_files_present = 1;
    repair_policy_make_plan(&in, &plan);
    expect_int("unknown spooler state never authorizes queue deletion",
               (plan.actions & PLAN_CLEAR_QUEUE) != 0, 0);

    in = healthy_inputs();
    in.queue_files_present = 1;
    repair_policy_make_plan(&in, &plan);
    expect_int("running spooler never deletes jobs just because files exist",
               (plan.actions & PLAN_CLEAR_QUEUE) != 0, 0);

    in = healthy_inputs();
    in.spooler_stopped = 1;
    in.queue_files_present = 0;
    repair_policy_make_plan(&in, &plan);
    expect_int("stopped spooler without queue files has nothing to clear",
               (plan.actions & PLAN_CLEAR_QUEUE) != 0, 0);

    in = healthy_inputs();
    in.server_running = 0;
    in.session_check_ok = 0;
    repair_policy_make_plan(&in, &plan);
    expect_int("stopped server is started even if session enumeration is unavailable",
               (plan.actions & PLAN_RESTART_SERVER) != 0, 1);

    expect_int("default spool directory allowed",
               repair_policy_spool_directory_allowed(
                   L"C:\\Windows\\System32\\spool\\PRINTERS", L"C:\\Windows"), 1);
    expect_int("spool directory trailing slash allowed",
               repair_policy_spool_directory_allowed(
                   L"C:\\Windows\\System32\\spool\\PRINTERS\\", L"C:\\Windows\\"), 1);
    expect_int("spool directory comparison ignores ASCII case",
               repair_policy_spool_directory_allowed(
                   L"c:\\WINDOWS\\system32\\SPOOL\\printers", L"c:\\windows"), 1);
    expect_int("custom spool directory is not auto-deleted",
               repair_policy_spool_directory_allowed(
                   L"D:\\CompanySpool", L"C:\\Windows"), 0);
    expect_int("spool parent directory is not accepted",
               repair_policy_spool_directory_allowed(
                   L"C:\\Windows\\System32\\spool", L"C:\\Windows"), 0);
    expect_int("path traversal is not accepted",
               repair_policy_spool_directory_allowed(
                   L"C:\\Windows\\System32\\spool\\PRINTERS\\..\\DRIVERS",
                   L"C:\\Windows"), 0);
    expect_int("NULL spool directory rejected",
               repair_policy_spool_directory_allowed(NULL, L"C:\\Windows"), 0);
    expect_int("NULL Windows directory rejected",
               repair_policy_spool_directory_allowed(
                   L"C:\\Windows\\System32\\spool\\PRINTERS", NULL), 0);

    if (failures != 0) {
        fprintf(stderr, "%d policy test(s) failed\n", failures);
        return 1;
    }
    puts("All policy tests passed.");
    return 0;
}
