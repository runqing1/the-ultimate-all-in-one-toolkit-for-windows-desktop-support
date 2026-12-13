#include "net_policy.h"

#include <stdlib.h>
#include <string.h>
#include <wctype.h>

static wchar_t *trim(wchar_t *text)
{
    wchar_t *end;
    while (*text == L' ' || *text == L'\t' || *text == L'\r' ||
           *text == L'\n') {
        ++text;
    }
    end = text + wcslen(text);
    while (end > text &&
           (end[-1] == L' ' || end[-1] == L'\t' || end[-1] == L'\r' ||
            end[-1] == L'\n')) {
        *--end = L'\0';
    }
    if (end - text >= 2 && text[0] == L'"' && end[-1] == L'"') {
        text[end - text - 1] = L'\0';
        ++text;
    }
    return text;
}

static int key_equals(const wchar_t *key, const wchar_t *expected)
{
    while (*key && *expected) {
        wchar_t a = towlower(*key++);
        wchar_t b = towlower(*expected++);
        if (a != b) return 0;
    }
    return *key == L'\0' && *expected == L'\0';
}

static void set_value(wchar_t *destination, size_t cch, const wchar_t *value)
{
    wcsncpy(destination, value, cch - 1);
    destination[cch - 1] = L'\0';
}

static void set_indexed(wchar_t targets[][NET_TEXT_CCH], int index,
                        const wchar_t *value)
{
    if (index >= 0 && index < NET_MAX_TARGETS) {
        set_value(targets[index], NET_TEXT_CCH, value);
    }
}

void net_config_defaults(NetConfig *c)
{
    if (c == NULL) return;
    memset(c, 0, sizeof(*c));
    set_value(c->gateway, NET_TEXT_CCH, L"auto");
    set_indexed(c->public_ips, 0, L"223.5.5.5");
    set_indexed(c->public_ips, 1, L"114.114.114.114");
    set_indexed(c->https_urls, 0, L"https://www.baidu.com");
    set_value(c->dns_resolve_name, NET_TEXT_CCH, L"www.baidu.com");
    c->ping_timeout_ms = 1500;
}

int net_config_parse_ini(const wchar_t *text, NetConfig *c)
{
    const wchar_t *cursor;
    int in_targets = 1;

    if (text == NULL || c == NULL) return 0;
    cursor = text;
    while (*cursor) {
        const wchar_t *line_end = wcschr(cursor, L'\n');
        size_t length = line_end ? (size_t)(line_end - cursor) : wcslen(cursor);
        wchar_t line[1024];
        wchar_t *clean;
        wchar_t *equals;

        if (length >= sizeof(line) / sizeof(line[0])) length = 1023;
        wcsncpy(line, cursor, length);
        line[length] = L'\0';
        clean = trim(line);

        if (*clean == L'\0' || *clean == L';' || *clean == L'#') {
            goto next_line;
        }
        if (*clean == L'[') {
            wchar_t *close = wcschr(clean, L']');
            if (close != NULL) {
                *close = L'\0';
                in_targets = key_equals(trim(clean + 1), L"Targets");
            }
            goto next_line;
        }
        if (!in_targets) goto next_line;

        equals = wcschr(clean, L'=');
        if (equals == NULL) goto next_line;
        *equals = L'\0';
        {
            wchar_t *key = trim(clean);
            wchar_t *value = trim(equals + 1);
            if (key_equals(key, L"Gateway")) {
                set_value(c->gateway, NET_TEXT_CCH, value);
            } else if (key_equals(key, L"SameSubnetReference")) {
                set_value(c->same_subnet, NET_TEXT_CCH, value);
            } else if (key_equals(key, L"OtherSiteReference1")) {
                set_value(c->other_sites[0], NET_TEXT_CCH, value);
            } else if (key_equals(key, L"OtherSiteReference2")) {
                set_value(c->other_sites[1], NET_TEXT_CCH, value);
            } else if (key_equals(key, L"PublicIP1")) {
                set_indexed(c->public_ips, 0, value);
            } else if (key_equals(key, L"PublicIP2")) {
                set_indexed(c->public_ips, 1, value);
            } else if (key_equals(key, L"PublicIP3")) {
                set_indexed(c->public_ips, 2, value);
            } else if (key_equals(key, L"InternalDNS1")) {
                set_indexed(c->dns_servers, 0, value);
            } else if (key_equals(key, L"InternalDNS2")) {
                set_indexed(c->dns_servers, 1, value);
            } else if (key_equals(key, L"DNS1")) {
                set_indexed(c->dns_servers, 0, value);
            } else if (key_equals(key, L"DNS2")) {
                set_indexed(c->dns_servers, 1, value);
            } else if (key_equals(key, L"HTTPS1")) {
                set_indexed(c->https_urls, 0, value);
            } else if (key_equals(key, L"HTTPS2")) {
                set_indexed(c->https_urls, 1, value);
            } else if (key_equals(key, L"HTTPS3")) {
                set_indexed(c->https_urls, 2, value);
            } else if (key_equals(key, L"DNSResolveName")) {
                set_value(c->dns_resolve_name, NET_TEXT_CCH, value);
            } else if (key_equals(key, L"PingTimeoutMs")) {
                int timeout = (int)wcstol(value, NULL, 10);
                if (timeout >= 500 && timeout <= 10000) {
                    c->ping_timeout_ms = timeout;
                }
            }
        }

next_line:
        if (line_end == NULL) break;
        cursor = line_end + 1;
    }
    return 1;
}

void net_policy_evaluate(const NetEvidence *e, NetConclusion *c)
{
    unsigned int f = 0;
    NetPrimary primary = NET_PRIMARY_UNKNOWN;
    NetScope scope = NET_SCOPE_UNKNOWN;
    int other_ok = 0;
    int other_fail = 0;
    int i;

    if (e == NULL || c == NULL) return;
    for (i = 0; i < 2; ++i) {
        if (e->other_site_tested[i]) {
            if (e->other_site_reachable[i]) ++other_ok;
            else ++other_fail;
        }
    }
    if (other_ok == 0 && other_fail == 0 && e->other_sites_configured) {
        if (e->other_sites_reachable) other_ok = 1;
        else other_fail = 1;
    }

    if (!e->adapter_enabled) f |= NET_FINDING_ADAPTER_DISABLED;
    if (!e->link_connected) f |= NET_FINDING_LINK_DOWN;
    if (e->apipa) f |= NET_FINDING_APIPA;
    if (e->dhcp_enabled && e->valid_ip && !e->dhcp_server_found)
        f |= NET_FINDING_DHCP_NO_SERVER;
    if (!e->gateway_configured) f |= NET_FINDING_NO_GATEWAY;
    if (e->gateway_probe_enabled && !e->gateway_reachable)
        f |= NET_FINDING_GATEWAY_NO_REPLY;
    if (e->same_subnet_configured && !e->same_subnet_reachable)
        f |= NET_FINDING_SAME_SUBNET_NO_REPLY;
    if (other_fail > 0 && other_ok > 0)
        f |= NET_FINDING_INTRANET_PARTIAL;
    else if (other_fail > 0)
        f |= NET_FINDING_INTRANET_OUTAGE;
    if (e->public_ip_configured && !e->public_ip_reachable)
        f |= NET_FINDING_PUBLIC_IP_FAIL;
    if (e->dns_tested && !e->dns_resolution_ok) f |= NET_FINDING_DNS_FAIL;
    if (e->https_configured && !e->https_reachable) f |= NET_FINDING_HTTPS_FAIL;
    if (e->proxy_enabled || e->proxy_auto_config) f |= NET_FINDING_PROXY;
    if (e->adapter_query_failed) f |= NET_FINDING_ADAPTER_QUERY_FAIL;
    if (e->multiple_default_gateways) f |= NET_FINDING_MULTI_GATEWAY;
    if (e->multiple_active_adapters) f |= NET_FINDING_MULTIPLE_ADAPTERS;
    if (e->route_nonphysical) f |= NET_FINDING_ROUTE_NONPHYSICAL;
    if (e->internal_dns_tested && e->internal_dns_ok &&
        e->dns_tested && !e->dns_resolution_ok)
        f |= NET_FINDING_DNS_CLIENT_MISMATCH;

    if (e->adapter_query_failed &&
        !e->https_reachable && !e->public_ip_reachable) {
        primary = NET_PRIMARY_UNKNOWN;
        scope = NET_SCOPE_UNKNOWN;
    } else if (!e->adapter_present || !e->adapter_enabled || !e->link_connected) {
        primary = NET_PRIMARY_LOCAL_LINK;
        scope = NET_SCOPE_THIS_PC_ONLY;
    } else if (e->ip_conflict) {
        primary = NET_PRIMARY_IP_CONFLICT;
        scope = NET_SCOPE_LOCAL_SEGMENT;
    } else if (!e->valid_ip) {
        primary = NET_PRIMARY_DHCP;
        scope = NET_SCOPE_LOCAL_SEGMENT;
    } else if (other_fail > 0) {
        primary = other_ok > 0 ? NET_PRIMARY_INTRANET_PARTIAL
                               : NET_PRIMARY_INTRANET_CORE;
        scope = other_ok > 0 ? NET_SCOPE_INTRANET_REFERENCE
                             : NET_SCOPE_MULTIPLE_SEGMENTS;
    } else if (e->https_reachable || e->public_ip_reachable) {
        /* Successful HTTPS outweighs ICMP and standalone probe failures. */
        if (e->https_reachable) {
            primary = NET_PRIMARY_ONLINE;
        } else if (e->dns_tested && !e->dns_resolution_ok) {
            primary = NET_PRIMARY_DNS;
        } else if (e->https_configured && !e->https_reachable) {
            primary = NET_PRIMARY_PROXY_OR_HTTPS;
        } else {
            primary = NET_PRIMARY_ONLINE;
        }
    } else if (!e->gateway_configured) {
        primary = NET_PRIMARY_LOCAL_CONFIG;
        scope = NET_SCOPE_THIS_PC_ONLY;
    } else if (e->gateway_probe_enabled && !e->gateway_reachable &&
               other_ok == 0) {
        primary = NET_PRIMARY_GATEWAY_ACCESS;
        scope = (e->same_subnet_configured && !e->same_subnet_reachable)
                    ? NET_SCOPE_LOCAL_SEGMENT : NET_SCOPE_UNKNOWN;
    } else if (e->public_ip_configured && !e->public_ip_reachable) {
        primary = NET_PRIMARY_EGRESS_OR_POLICY;
        scope = NET_SCOPE_PUBLIC_INTERNET;
    } else if (e->dns_tested && !e->dns_resolution_ok) {
        primary = NET_PRIMARY_DNS;
    } else if (e->https_configured && !e->https_reachable) {
        primary = NET_PRIMARY_PROXY_OR_HTTPS;
    } else if (e->valid_ip && e->gateway_reachable) {
        primary = NET_PRIMARY_INTRANET_OK_PUBLIC_UNKNOWN;
    }

    c->primary = primary;
    c->scope = scope;
    c->findings = f;
}

int net_target_is_confirmed(unsigned long if_index,
                            unsigned long route_if_index,
                            int physical_count, int active_count,
                            int selected_is_only_active)
{
    if (if_index == 0) return 0;
    if (route_if_index != 0) return route_if_index == if_index;
    if (physical_count == 1) return 1;
    return active_count == 1 && selected_is_only_active;
}

static wchar_t path_norm_char(wchar_t c)
{
    if (c == L'/') return L'\\';
    return (wchar_t)towlower(c);
}

static int path_equal_ci(const wchar_t *a, const wchar_t *b)
{
    while (*a && *b) {
        if (path_norm_char(*a) != path_norm_char(*b)) return 0;
        ++a;
        ++b;
    }
    while (*a == L'\\' || *a == L'/') ++a;
    while (*b == L'\\' || *b == L'/') ++b;
    return *a == L'\0' && *b == L'\0';
}

static int path_has_prefix(const wchar_t *path, const wchar_t *prefix,
                           size_t *prefix_length)
{
    size_t length;
    size_t i;
    if (prefix_length != NULL) *prefix_length = 0;
    if (path == NULL || prefix == NULL || prefix[0] == L'\0') return 0;
    length = wcslen(prefix);
    while (length > 0 && (prefix[length - 1] == L'\\' ||
                          prefix[length - 1] == L'/')) --length;
    for (i = 0; i < length; ++i) {
        if (path_norm_char(path[i]) != path_norm_char(prefix[i])) return 0;
    }
    if (path[length] != L'\0' && path[length] != L'\\' &&
        path[length] != L'/') return 0;
    if (prefix_length != NULL) *prefix_length = length;
    return 1;
}

static int name_has_prefix_ci(const wchar_t *name, const wchar_t *prefix)
{
    while (*prefix) {
        if (towlower(*name++) != towlower(*prefix++)) return 0;
    }
    return 1;
}

static int simple_log_name(const wchar_t *name)
{
    size_t length;
    if (name == NULL || name[0] == L'\0' || wcspbrk(name, L"\\/") != NULL)
        return 0;
    if (wcscmp(name, L".") == 0 || wcscmp(name, L"..") == 0) return 0;
    length = wcslen(name);
    return length >= 5 && path_equal_ci(name + length - 4, L".log");
}

int net_helper_log_path_allowed(const wchar_t *path,
                                const wchar_t *program_data,
                                const wchar_t *temp_directory)
{
    const wchar_t *slash;
    const wchar_t *name;
    size_t directory_length;
    wchar_t expected[512];
    wchar_t directory[512];

    if (path == NULL || path[0] == L'\0' || wcslen(path) >= 512) return 0;
    if (wcspbrk(path, L"\"<>|*?") != NULL || wcsstr(path, L"..") != NULL)
        return 0;
    if (path[0] != L'\\' && !(iswalpha(path[0]) && path[1] == L':')) return 0;
    slash = wcsrchr(path, L'\\');
    if (slash == NULL) slash = wcsrchr(path, L'/');
    if (slash == NULL || !simple_log_name(slash + 1)) return 0;
    name = slash + 1;
    directory_length = (size_t)(slash - path);
    if (directory_length == 0 || directory_length >= 512) return 0;
    wcsncpy(directory, path, directory_length);
    directory[directory_length] = L'\0';

    if (program_data != NULL && program_data[0] != L'\0') {
        swprintf(expected, 512, L"%ls\\PrinterRepair\\Logs", program_data);
        expected[511] = L'\0';
        if (path_equal_ci(directory, expected) && name[0] != L'\0') return 1;
    }
    if (temp_directory != NULL && temp_directory[0] != L'\0') {
        size_t temp_length = 0;
        if (path_has_prefix(directory, temp_directory, &temp_length)) {
            const wchar_t *relative = directory + temp_length;
            while (*relative == L'\\' || *relative == L'/') ++relative;
            if (*relative == L'\0' &&
                name_has_prefix_ci(name, L"PrinterRepair_"))
                return 1;
        }
    }
    return 0;
}

const wchar_t *net_primary_text(NetPrimary p)
{
    switch (p) {
    case NET_PRIMARY_ONLINE: return L"所配置的网络探测均正常";
    case NET_PRIMARY_INTRANET_OK_PUBLIC_UNKNOWN:
        return L"本机和网关基础连通正常，但没有可用的公网端到端探测，无法判断外网状态";
    case NET_PRIMARY_LOCAL_LINK: return L"本机网卡、网线或无线连接存在问题";
    case NET_PRIMARY_LOCAL_CONFIG: return L"本机 IP、网关或路由配置异常";
    case NET_PRIMARY_DHCP: return L"未能正常从 DHCP 获取地址";
    case NET_PRIMARY_IP_CONFLICT: return L"检测到 IP 地址冲突";
    case NET_PRIMARY_GATEWAY_ACCESS: return L"本机到网关或本网段的连接缺乏响应";
    case NET_PRIMARY_INTRANET_CORE: return L"网关可用，但已配置的其他内网参考目标均不可达";
    case NET_PRIMARY_INTRANET_PARTIAL: return L"部分其他内网参考目标不可达；可能是单个区域、路由或目标主机问题";
    case NET_PRIMARY_EGRESS_OR_POLICY: return L"内网正常，公网 IP 探测失败；可能是出口、运营商或访问策略";
    case NET_PRIMARY_DNS: return L"公网 IP 正常，但域名解析失败";
    case NET_PRIMARY_PROXY_OR_HTTPS: return L"域名可解析，但 HTTPS 访问失败；需检查代理、证书或站点策略";
    default: return L"证据不足，无法确定故障层";
    }
}
