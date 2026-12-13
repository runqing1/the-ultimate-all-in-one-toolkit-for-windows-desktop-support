#ifndef TOOLBOX_NET_POLICY_H
#define TOOLBOX_NET_POLICY_H

#include <stddef.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NET_TEXT_CCH 256
#define NET_MAX_TARGETS 4

typedef struct NetConfig {
    wchar_t gateway[NET_TEXT_CCH];
    wchar_t same_subnet[NET_TEXT_CCH];
    wchar_t other_sites[2][NET_TEXT_CCH];
    wchar_t public_ips[NET_MAX_TARGETS][NET_TEXT_CCH];
    wchar_t dns_servers[NET_MAX_TARGETS][NET_TEXT_CCH];
    wchar_t https_urls[NET_MAX_TARGETS][NET_TEXT_CCH];
    wchar_t dns_resolve_name[NET_TEXT_CCH];
    int ping_timeout_ms;
} NetConfig;

typedef struct NetEvidence {
    int adapter_present;
    int adapter_enabled;
    int link_connected;
    int valid_ip;
    int apipa;
    int dhcp_enabled;
    int dhcp_server_found;
    int gateway_configured;
    int gateway_probe_enabled;
    int gateway_reachable;
    int same_subnet_configured;
    int same_subnet_reachable;
    int other_sites_configured;
    int other_sites_reachable;
    int other_site_tested[2];
    int other_site_reachable[2];
    int public_ip_configured;
    int public_ip_reachable;
    int dns_configured;
    int dns_tested;
    int dns_resolution_ok;
    int internal_dns_tested;
    int internal_dns_ok;
    int https_configured;
    int https_reachable;
    int proxy_enabled;
    int multiple_default_gateways;
    int multiple_active_adapters;
    int route_nonphysical;
    int adapter_query_failed;
    int proxy_auto_config;
    int ip_conflict;
} NetEvidence;

typedef enum NetScope {
    NET_SCOPE_UNKNOWN = 0,
    NET_SCOPE_THIS_PC_ONLY,
    NET_SCOPE_LOCAL_SEGMENT,
    NET_SCOPE_MULTIPLE_SEGMENTS,
    NET_SCOPE_INTRANET_REFERENCE,
    NET_SCOPE_PUBLIC_INTERNET
} NetScope;

typedef enum NetPrimary {
    NET_PRIMARY_UNKNOWN = 0,
    NET_PRIMARY_ONLINE,
    NET_PRIMARY_INTRANET_OK_PUBLIC_UNKNOWN,
    NET_PRIMARY_LOCAL_LINK,
    NET_PRIMARY_LOCAL_CONFIG,
    NET_PRIMARY_DHCP,
    NET_PRIMARY_IP_CONFLICT,
    NET_PRIMARY_GATEWAY_ACCESS,
    NET_PRIMARY_INTRANET_CORE,
    NET_PRIMARY_INTRANET_PARTIAL,
    NET_PRIMARY_EGRESS_OR_POLICY,
    NET_PRIMARY_DNS,
    NET_PRIMARY_PROXY_OR_HTTPS
} NetPrimary;

typedef struct NetConclusion {
    NetPrimary primary;
    NetScope scope;
    unsigned int findings;
} NetConclusion;

#define NET_FINDING_LINK_DOWN       (1u << 0)
#define NET_FINDING_ADAPTER_DISABLED (1u << 1)
#define NET_FINDING_APIPA           (1u << 2)
#define NET_FINDING_NO_GATEWAY      (1u << 3)
#define NET_FINDING_GATEWAY_NO_REPLY (1u << 4)
#define NET_FINDING_SAME_SUBNET_NO_REPLY (1u << 5)
#define NET_FINDING_INTRANET_OUTAGE (1u << 6)
#define NET_FINDING_PUBLIC_IP_FAIL  (1u << 7)
#define NET_FINDING_DNS_FAIL        (1u << 8)
#define NET_FINDING_HTTPS_FAIL      (1u << 9)
#define NET_FINDING_PROXY           (1u << 10)
#define NET_FINDING_MULTI_GATEWAY   (1u << 11)
#define NET_FINDING_DHCP_NO_SERVER (1u << 12)
#define NET_FINDING_MULTIPLE_ADAPTERS (1u << 13)
#define NET_FINDING_DNS_CLIENT_MISMATCH (1u << 14)
#define NET_FINDING_ADAPTER_QUERY_FAIL (1u << 15)
#define NET_FINDING_INTRANET_PARTIAL (1u << 16)
#define NET_FINDING_ROUTE_NONPHYSICAL (1u << 17)

void net_config_defaults(NetConfig *config);
int net_config_parse_ini(const wchar_t *text, NetConfig *config);
const wchar_t *net_primary_text(NetPrimary primary);

void net_policy_evaluate(const NetEvidence *evidence, NetConclusion *conclusion);
int net_target_is_confirmed(unsigned long if_index,
                            unsigned long route_if_index,
                            int physical_count, int active_count,
                            int selected_is_only_active);
int net_helper_log_path_allowed(const wchar_t *path,
                                const wchar_t *program_data,
                                const wchar_t *temp_directory);

#ifdef __cplusplus
}
#endif

#endif
