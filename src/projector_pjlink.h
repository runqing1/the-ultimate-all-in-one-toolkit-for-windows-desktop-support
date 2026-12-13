#ifndef TOOLBOX_PROJECTOR_PJLINK_H
#define TOOLBOX_PROJECTOR_PJLINK_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "projector_policy.h"
#include "repair.h"

typedef struct PrjPjlResult {
    PrjState connection_state;
    DWORD error_code;
    int authentication_required;
    int connected;
    int queried;
    int write_sent;
    int write_accepted;
    int write_confirmed;
    int current_input_after_write;
    int readback_connected;
    DWORD readback_error;
} PrjPjlResult;

void projector_pjlink_query(const PrjDevice *device, PrjPjlStatus *status,
                            PrjPjlResult *result, RepairContext *log);
int projector_pjlink_switch_input(const PrjDevice *device,
                                 const PrjPjlStatus *expected,
                                 int code, PrjPjlResult *result,
                                 RepairContext *log);

#endif
