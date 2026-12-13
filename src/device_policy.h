#ifndef PRINTER_REPAIR_DEVICE_POLICY_H
#define PRINTER_REPAIR_DEVICE_POLICY_H

#include <stddef.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum DeviceHint {
    DEVICE_HINT_NONE          = 0,
    DEVICE_HINT_JAM           = 1u << 0,
    DEVICE_HINT_PAPER         = 1u << 1,
    DEVICE_HINT_DOOR          = 1u << 2,
    DEVICE_HINT_OUTPUT_FULL   = 1u << 3,
    DEVICE_HINT_TONER         = 1u << 4,
    DEVICE_HINT_OFFLINE       = 1u << 5,
    DEVICE_HINT_PAUSED        = 1u << 6,
    DEVICE_HINT_INTERVENTION  = 1u << 7,
    DEVICE_HINT_SERVER        = 1u << 8,
    DEVICE_HINT_UNKNOWN_ERROR = 1u << 9,
    DEVICE_HINT_UNAVAILABLE   = 1u << 10,
    DEVICE_HINT_POWER_SAVE    = 1u << 11
} DeviceHint;

typedef struct DeviceSignals {
    int paper_jam;
    int paper_out;
    int paper_problem;
    int door_open;
    int output_bin_full;
    int toner_low;
    int no_toner;
    int offline;
    int work_offline;
    int paused;
    int user_intervention;
    int server_unknown;
    int server_offline;
    int error;
    int not_available;
    int power_save;
} DeviceSignals;

typedef enum DevicePortKind {
    DEVICE_PORT_UNKNOWN = 0,
    DEVICE_PORT_USB,
    DEVICE_PORT_SHARED,
    DEVICE_PORT_NETWORK,
    DEVICE_PORT_LOCAL
} DevicePortKind;

unsigned int device_policy_classify(const DeviceSignals *signals);
DevicePortKind device_policy_port_kind(const wchar_t *port_name);

/*
 * Extracts only the host from \\host\printer or \\host.
 * printer_name is tried first, then server_name.
 */
int device_policy_shared_host(const wchar_t *printer_name,
                               const wchar_t *server_name,
                               wchar_t *host, size_t host_cch);

#ifdef __cplusplus
}
#endif

#endif
