#include "projector_ddc.h"

#include <lowlevelmonitorconfigurationapi.h>
#include <physicalmonitorenumerationapi.h>
#include <stdio.h>
#include <string.h>

#include "repair_log.h"

static void read_vcp(HANDLE monitor, unsigned char code,
                     const char *capabilities, PrjDdcValue *value,
                     RepairContext *log, const wchar_t *device_name)
{
    MC_VCP_CODE_TYPE type = 0;
    DWORD current = 0;
    DWORD maximum = 0;
    value->supported_by_caps = prj_ddc_cap_supports(capabilities, code);
    if (!value->supported_by_caps) return;
    if (!GetVCPFeatureAndVCPFeatureReply(monitor, code, &type,
                                         &current, &maximum)) {
        value->error = GetLastError();
        repair_log(log, L"DDC %s VCP %02X read failed: %lu",
                   device_name, code, value->error);
        return;
    }
    value->queried = 1;
    value->type = (int)type;
    value->value = (int)current;
    value->maximum = (int)maximum;
    repair_log(log, L"DDC %s VCP %02X: type=%d current=%lu max=%lu",
               device_name, code, type, current, maximum);
}

void projector_ddc_collect(PrjDisplay *display, PrjDdcState *state,
                           RepairContext *log)
{
    PHYSICAL_MONITOR physical = {0};

    if (display == NULL || state == NULL) return;
    ZeroMemory(state, sizeof(*state));
    if (display->monitor == NULL) return;
    state->attempted = 1;
    if (!GetPhysicalMonitorsFromHMONITOR(display->monitor, 1, &physical)) {
        repair_log(log, L"DDC %s physical monitor enumeration failed: %lu",
                   display->device_name, GetLastError());
        return;
    }
    {
        DWORD length = 0;
        if (!GetCapabilitiesStringLength(physical.hPhysicalMonitor, &length) ||
            length == 0 || length > PRJ_DDC_CAP_CCH) {
            repair_log(log, L"DDC %s capabilities length unavailable: %lu len=%lu",
                       display->device_name, GetLastError(), length);
            DestroyPhysicalMonitors(1, &physical);
            return;
        }
        if (!CapabilitiesRequestAndCapabilitiesReply(
                physical.hPhysicalMonitor, state->capabilities, length)) {
            repair_log(log, L"DDC %s capabilities request failed: %lu",
                       display->device_name, GetLastError());
            DestroyPhysicalMonitors(1, &physical);
            return;
        }
        state->capabilities_read = 1;
        state->available = 1;
    }

    read_vcp(physical.hPhysicalMonitor, PRJ_VCP_BRIGHTNESS,
             state->capabilities, &state->brightness, log,
             display->device_name);
    read_vcp(physical.hPhysicalMonitor, PRJ_VCP_CONTRAST,
             state->capabilities, &state->contrast, log,
             display->device_name);
    read_vcp(physical.hPhysicalMonitor, PRJ_VCP_INPUT,
             state->capabilities, &state->input, log,
             display->device_name);
    DestroyPhysicalMonitors(1, &physical);
}

int projector_ddc_write_level(PrjDisplay *display, PrjDdcState *state,
                              PrjMatch match, int contrast, int value,
                              PrjDdcWriteResult *write, RepairContext *log)
{
    DWORD count = 1;
    PHYSICAL_MONITOR physical = {0};
    PrjDdcValue *before;
    unsigned char code;
    int result = 0;

    if (write == NULL) return 0;
    ZeroMemory(write, sizeof(*write));
    write->readback = -1;
    write->before = -1;
    if (display == NULL || state == NULL || display->monitor == NULL) return 0;
    before = contrast ? &state->contrast : &state->brightness;
    code = contrast ? PRJ_VCP_CONTRAST : PRJ_VCP_BRIGHTNESS;
    if (match != PRJ_MATCH_UNIQUE ||
        !GetPhysicalMonitorsFromHMONITOR(display->monitor, count, &physical))
        return 0;

    {
        MC_VCP_CODE_TYPE type = 0;
        DWORD current = 0, maximum = 0;
        if (!GetVCPFeatureAndVCPFeatureReply(physical.hPhysicalMonitor, code,
                                             &type, &current, &maximum)) {
            before->error = GetLastError();
            write->error = before->error;
            DestroyPhysicalMonitors(1, &physical);
            return 0;
        }
        before->supported_by_caps = prj_ddc_cap_supports(
            state->capabilities, code);
        before->queried = 1;
        before->type = (int)type;
        before->value = (int)current;
        before->maximum = (int)maximum;
        write->before = (int)current;
        if (!before->supported_by_caps || type != MC_SET_PARAMETER ||
            !prj_level_write_allowed(match, before->maximum, value)) {
            DestroyPhysicalMonitors(1, &physical);
            return 0;
        }
    }

    if (!SetVCPFeature(physical.hPhysicalMonitor, code, (DWORD)value)) {
        before->error = GetLastError();
        write->error = before->error;
        repair_log(log, L"DDC %s VCP %02X write failed: %lu",
                   display->device_name, code, before->error);
        DestroyPhysicalMonitors(1, &physical);
        return 0;
    }
    write->sent = 1;
    DestroyPhysicalMonitors(1, &physical);
    Sleep(150);

    /* 重新枚举并回读，不能把 SetVCPFeature 返回成功直接当成生效。 */
    if (!GetPhysicalMonitorsFromHMONITOR(display->monitor, count, &physical)) {
        write->readback_error = GetLastError();
        return 1;
    }
    {
        MC_VCP_CODE_TYPE type = 0;
        DWORD current = 0, maximum = 0;
        if (GetVCPFeatureAndVCPFeatureReply(physical.hPhysicalMonitor, code,
                                             &type, &current, &maximum)) {
            before->queried = 1;
            before->error = 0;
            before->value = (int)current;
            before->maximum = (int)maximum;
            before->type = (int)type;
            write->readback = (int)current;
            write->confirmed = (int)current == value;
            result = 1;
        } else {
            write->readback_error = GetLastError();
            before->error = write->readback_error;
        }
    }
    DestroyPhysicalMonitors(1, &physical);
    repair_log(log, L"DDC %s VCP %02X write target=%d sent=%d confirmed=%d",
               display->device_name, code, value, write->sent,
               write->confirmed);
    return result;
}
