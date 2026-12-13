#ifndef TOOLBOX_PROJECTOR_REPORT_H
#define TOOLBOX_PROJECTOR_REPORT_H

#include "projector_pjlink.h"
#include "projector_ddc.h"

#define PRJ_REPORT_CCH 32768
#define PRJ_ROOM_INPUT_CCH 128

typedef struct PrjDiagnosis {
    PrjDisplayList displays;
    PrjDdcState ddc;
    PrjPjlStatus pjl;
    PrjPjlResult pjl_result;
    PrjMatch match;
    int profile_index;
    int selected_display;
    int manual_room;
    wchar_t room[PRJ_ROOM_CCH];
    wchar_t output[PRJ_REPORT_CCH];
    wchar_t conclusion[512];
    wchar_t next_step[1024];
    wchar_t observation[128];
    int has_run;
    int modified;
    int level_write_attempted;
    int level_write_sent;
    int level_write_confirmed;
    int level_write_contrast;
    int level_write_target;
    int level_before_value;
    int level_before_valid;
    int level_readback;
    int level_readback_valid;
    int level_readback_error;
    int level_restore;
    int restore_attempted[2];
    int restore_sent[2];
    int restore_confirmed[2];
    int restore_target[2];
    int restore_before[2];
    int restore_readback[2];
    DWORD restore_error[2];
    int input_before;
    int input_before_valid;
    int input_target;
    int display_collected;
    int config_errors;
    int config_count;
    int config_loaded_count;
    int config_load_result;
    const PrjConfig *config;
} PrjDiagnosis;

void projector_report_build(PrjDiagnosis *diagnosis, RepairContext *log);
const wchar_t *projector_report_input_name(const PrjDevice *device, int code);
void projector_report_format_code(int code, wchar_t *out, size_t cch);

#endif
