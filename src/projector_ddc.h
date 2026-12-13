#ifndef TOOLBOX_PROJECTOR_DDC_H
#define TOOLBOX_PROJECTOR_DDC_H

#include "projector_display.h"

#define PRJ_VCP_BRIGHTNESS 0x10
#define PRJ_VCP_CONTRAST 0x12
#define PRJ_VCP_INPUT 0x60
#define PRJ_DDC_CAP_CCH 2048

typedef struct PrjDdcValue {
    int supported_by_caps;
    int queried;
    int value;
    int maximum;
    int type;
    DWORD error;
} PrjDdcValue;

typedef struct PrjDdcState {
    int attempted;
    int available;
    int capabilities_read;
    char capabilities[PRJ_DDC_CAP_CCH];
    PrjDdcValue brightness;
    PrjDdcValue contrast;
    PrjDdcValue input;
} PrjDdcState;

typedef struct PrjDdcWriteResult {
    int sent;
    int confirmed;
    int readback;
    int before;
    DWORD error;
    DWORD readback_error;
} PrjDdcWriteResult;

void projector_ddc_collect(PrjDisplay *display, PrjDdcState *state,
                           RepairContext *log);
/* 写入前重新读取；write->sent 与回读是否确认分开记录。 */
int projector_ddc_write_level(PrjDisplay *display, PrjDdcState *state,
                              PrjMatch match, int contrast, int value,
                              PrjDdcWriteResult *write, RepairContext *log);

#endif
