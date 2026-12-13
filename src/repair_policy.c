#include "repair_policy.h"

#include <string.h>
#ifdef _WIN32
#include <wchar.h>
#endif

#ifdef _WIN32
typedef wchar_t policy_char;
#define POLICY_TEXT(text) L##text
#define POLICY_CHAR(c) L##c
#else
typedef char policy_char;
#define POLICY_TEXT(text) text
#define POLICY_CHAR(c) c
#endif

static int has_extension(const policy_char *name, const policy_char *extension)
{
    size_t name_length;
    size_t extension_length;
    const policy_char *candidate;
    size_t i;

    if (name == NULL || name[0] == POLICY_CHAR('\0')) {
        return 0;
    }

#ifdef _WIN32
    name_length = wcslen(name);
    extension_length = wcslen(extension);
#else
    name_length = strlen(name);
    extension_length = strlen(extension);
#endif
    if (name_length < extension_length + 1) {
        return 0;
    }

    candidate = name + name_length - extension_length;
    if (candidate[-1] != POLICY_CHAR('.')) {
        return 0;
    }

    for (i = 0; i < extension_length; ++i) {
        policy_char current = candidate[i];
        if (current >= POLICY_CHAR('A') && current <= POLICY_CHAR('Z')) {
            current = (policy_char)(current - POLICY_CHAR('A') +
                                    POLICY_CHAR('a'));
        }
        if (current != extension[i]) {
            return 0;
        }
    }
    return 1;
}

int repair_policy_is_queue_file(const policy_char *name)
{
    /* Do not inspect paths here. The caller supplies one FindData file name. */
    return has_extension(name, POLICY_TEXT("spl")) ||
           has_extension(name, POLICY_TEXT("shd"));
}

static wchar_t lower_wide(wchar_t c)
{
    if (c >= L'A' && c <= L'Z') {
        return (wchar_t)(c - L'A' + L'a');
    }
    return c;
}

int repair_policy_spool_directory_allowed(const wchar_t *directory,
                                          const wchar_t *windows_directory)
{
    static const wchar_t suffix[] = L"\\system32\\spool\\printers";
    size_t directory_length;
    size_t windows_length;
    size_t suffix_length;
    size_t normalized_length;
    size_t prefix_length;
    size_t i;

    if (directory == NULL || windows_directory == NULL ||
        directory[0] == L'\0' || windows_directory[0] == L'\0') {
        return 0;
    }

    directory_length = wcslen(directory);
    windows_length = wcslen(windows_directory);
    suffix_length = sizeof(suffix) / sizeof(suffix[0]) - 1;

    while (directory_length > 0 &&
           (directory[directory_length - 1] == L'\\' ||
            directory[directory_length - 1] == L'/')) {
        --directory_length;
    }
    while (windows_length > 0 &&
           (windows_directory[windows_length - 1] == L'\\' ||
            windows_directory[windows_length - 1] == L'/')) {
        --windows_length;
    }

    if (directory_length < windows_length + suffix_length ||
        directory[windows_length] == L'\0' ||
        (directory[windows_length] != L'\\' &&
         directory[windows_length] != L'/')) {
        return 0;
    }

    for (i = 0; i < windows_length; ++i) {
        if (lower_wide(directory[i]) != lower_wide(windows_directory[i])) {
            return 0;
        }
    }

    prefix_length = windows_length;
    normalized_length = directory_length - prefix_length;
    if (normalized_length != suffix_length) {
        return 0;
    }

    for (i = 0; i < suffix_length; ++i) {
        if (lower_wide(directory[prefix_length + i]) != suffix[i]) {
            return 0;
        }
    }

    for (i = 0; i < directory_length; ++i) {
        if (directory[i] == L'.' && i + 1 < directory_length &&
            (directory[i + 1] == L'\\' || directory[i + 1] == L'/')) {
            return 0;
        }
    }

    return 1;
}

void repair_policy_make_plan(const RepairInputs *inputs, RepairPlan *plan)
{
    if (inputs == NULL || plan == NULL) {
        return;
    }

    plan->actions = PLAN_RESTART_SPOOLER;
    plan->clear_requires_confirmation = 1;

    if (inputs->server_running) {
        if (inputs->session_check_ok && !inputs->shared_sessions_present) {
            plan->actions |= PLAN_RESTART_SERVER;
        }
    } else {
        /* A stopped Server has no sessions to interrupt and should be started. */
        plan->actions |= PLAN_RESTART_SERVER;
    }

    if (inputs->spooler_stopped && inputs->queue_files_present) {
        plan->actions |= PLAN_CLEAR_QUEUE;
    }
}
