#ifndef TOOLBOX_NETWORK_H
#define TOOLBOX_NETWORK_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include "net_policy.h"
#include "repair.h"

#define NET_ADAPTER_CCH 256

typedef struct NetworkReport {
    NetConfig config;
    NetEvidence evidence;
    NetConclusion conclusion;

    wchar_t adapter_name[NET_ADAPTER_CCH];
    wchar_t adapter_description[NET_ADAPTER_CCH];
    wchar_t adapter_guid[NET_ADAPTER_CCH];
    wchar_t mac[64];
    wchar_t ipv4[64];
    wchar_t mask[64];
    wchar_t gateway[64];
    wchar_t gateway_mac[64];
    wchar_t dhcp_server[64];
    wchar_t dns_servers[512];
    wchar_t driver_version[128];
    ULONG if_index;
    ULONG route_if_index;
    int adapter_selected;
    int adapter_wireless;
    int static_address;
    int dhcp_enabled;
    int gateway_count;
    int route_selection_known;
    int target_confirmed;
    int diagnosis_completed;
    int diagnosis_current;
    int report_truncated;
} NetworkReport;

void network_report_init(NetworkReport *report);
int network_load_config(NetworkReport *report, RepairContext *log);
int network_collect_adapter(NetworkReport *report, RepairContext *log);
void network_probe(NetworkReport *report, RepairContext *log);
void network_write_summary(NetworkReport *report, RepairContext *log);
int network_save_text_report(NetworkReport *report, RepairContext *log,
                             const wchar_t *path);

int network_repair_dhcp(NetworkReport *report, RepairContext *log);
int network_repair_flush(NetworkReport *report, RepairContext *log);
int network_repair_restart_adapter(NetworkReport *report, RepairContext *log);
int network_repair_winsock(RepairContext *log);
int network_helper_main(const wchar_t *action, ULONG if_index,
                        const wchar_t *log_path);

#endif
