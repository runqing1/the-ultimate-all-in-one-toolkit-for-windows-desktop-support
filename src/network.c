#include "network.h"
#include "repair_log.h"

#include <iphlpapi.h>
#include <icmpapi.h>
#include <ipexport.h>
#include <winhttp.h>
#include <windns.h>
#include <stdio.h>
#include <stdlib.h>

#define NET_WORK_TIMEOUT 2500

static void ensure_winsock(void)
{
    static int initialized = 0;
    if (!initialized) {
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) == 0) {
            initialized = 1;
        }
    }
}

static void copy_text(wchar_t *dst, size_t cch, const wchar_t *src)
{
    if (dst == NULL || cch == 0) return;
    if (src == NULL) src = L"";
    wcsncpy(dst, src, cch - 1);
    dst[cch - 1] = L'\0';
}

static void format_ipv4(const SOCKET_ADDRESS *address, wchar_t *out, size_t cch)
{
    char narrow[INET_ADDRSTRLEN] = {0};
    if (out == NULL || cch == 0) return;
    out[0] = L'\0';
    if (address == NULL || address->lpSockaddr == NULL ||
        address->iSockaddrLength < (int)sizeof(SOCKADDR_IN)) return;
    if (address->lpSockaddr->sa_family != AF_INET) return;
    if (InetNtopA(AF_INET, &((SOCKADDR_IN *)address->lpSockaddr)->sin_addr,
                  narrow, sizeof(narrow)) != NULL) {
        MultiByteToWideChar(CP_ACP, 0, narrow, -1, out, (int)cch);
        out[cch - 1] = L'\0';
    }
}

static int parse_ipv4(const wchar_t *text, IPAddr *address)
{
    char narrow[64];
    if (text == NULL || address == NULL || text[0] == L'\0') return 0;
    if (WideCharToMultiByte(CP_ACP, 0, text, -1, narrow, sizeof(narrow),
                            NULL, NULL) == 0) return 0;
    *address = inet_addr(narrow);
    return *address != INADDR_NONE;
}

static int ping_ip(const wchar_t *target, int timeout_ms, DWORD *rtt,
                   DWORD *status)
{
    IPAddr destination;
    HANDLE icmp;
    unsigned char request[32] = "ITDeskNetDiagnostic";
    unsigned char reply[sizeof(ICMP_ECHO_REPLY) + 64];
    DWORD result;
    IP_OPTION_INFORMATION options;

    ensure_winsock();
    if (!parse_ipv4(target, &destination)) {
        if (status) *status = ERROR_INVALID_PARAMETER;
        return 0;
    }
    icmp = IcmpCreateFile();
    if (icmp == INVALID_HANDLE_VALUE) {
        if (status) *status = GetLastError();
        return 0;
    }
    ZeroMemory(&options, sizeof(options));
    options.Ttl = 64;
    result = IcmpSendEcho(icmp, destination, request, sizeof(request), &options,
                          reply, sizeof(reply), timeout_ms);
    if (result > 0) {
        ICMP_ECHO_REPLY *echo = (ICMP_ECHO_REPLY *)reply;
        if (status) *status = echo->Status;
        if (rtt) *rtt = echo->RoundTripTime;
        IcmpCloseHandle(icmp);
        return echo->Status == IP_SUCCESS;
    }
    if (status) *status = GetLastError();
    IcmpCloseHandle(icmp);
    return 0;
}

static void log_ping(RepairContext *log, const wchar_t *label,
                     const wchar_t *target, int timeout, int *reachable)
{
    DWORD rtt = 0;
    DWORD status = 0;
    int ok;
    if (target == NULL || target[0] == L'\0' ||
        _wcsicmp(target, L"auto") == 0) return;
    ok = ping_ip(target, timeout, &rtt, &status);
    if (reachable != NULL) *reachable = ok;
    repair_log(log, L"PING %s %s: ok=%d rtt=%lums status=%lu",
               label, target, ok, rtt, status);
    repair_progress(log, L"正在探测 %s：%s ...", label, target);
}

void network_report_init(NetworkReport *report)
{
    if (report == NULL) return;
    ZeroMemory(report, sizeof(*report));
    net_config_defaults(&report->config);
}

int network_load_config(NetworkReport *report, RepairContext *log)
{
    wchar_t path[REPAIR_PATH_CCH] = {0};
    wchar_t *text = NULL;
    HANDLE file;
    LARGE_INTEGER size;
    DWORD read;
    DWORD bytes;
    int ok;

    if (report == NULL) return 0;
    if (GetModuleFileNameW(NULL, path, REPAIR_PATH_CCH) == 0) return 0;
    path[REPAIR_PATH_CCH - 1] = L'\0';
    {
        wchar_t *slash = wcsrchr(path, L'\\');
        if (slash != NULL) slash[1] = L'\0';
        wcsncat(path, L"network-targets.ini", REPAIR_PATH_CCH - wcslen(path) - 1);
    }

    file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        repair_log(log, L"Network target config not found at %s; using defaults", path);
        return 0;
    }
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 ||
        size.QuadPart > 1024 * 1024) {
        CloseHandle(file);
        return 0;
    }
    bytes = (DWORD)size.QuadPart;
    text = (wchar_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                                (bytes + 3) * sizeof(char) + sizeof(wchar_t));
    if (text == NULL) {
        CloseHandle(file);
        return 0;
    }
    if (!ReadFile(file, text, bytes, &read, NULL) || read != bytes) {
        CloseHandle(file);
        HeapFree(GetProcessHeap(), 0, text);
        return 0;
    }
    CloseHandle(file);

    /* Accept UTF-8 with/without BOM and UTF-16 LE INI files. */
    if (bytes >= 2 && ((unsigned char *)text)[0] == 0xFF &&
        ((unsigned char *)text)[1] == 0xFE) {
        size_t chars = (bytes - 2) / sizeof(wchar_t);
        wchar_t *wide = (wchar_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                                              (chars + 1) * sizeof(wchar_t));
        if (wide == NULL) {
            HeapFree(GetProcessHeap(), 0, text);
            return 0;
        }
        CopyMemory(wide, (unsigned char *)text + 2, chars * sizeof(wchar_t));
        wide[chars] = L'\0';
        HeapFree(GetProcessHeap(), 0, text);
        text = wide;
    } else {
        const char *source = (char *)text;
        int source_bytes = (int)bytes;
        wchar_t *wide = (wchar_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                                             (bytes + 1) * sizeof(wchar_t));
        int converted;
        if (wide == NULL) {
            HeapFree(GetProcessHeap(), 0, text);
            return 0;
        }
        if (bytes >= 3 && (unsigned char)source[0] == 0xEF &&
            (unsigned char)source[1] == 0xBB &&
            (unsigned char)source[2] == 0xBF) {
            source += 3;
            source_bytes -= 3;
        }
        converted = MultiByteToWideChar(CP_UTF8, 0, source, source_bytes,
                                         wide, (int)bytes);
        if (converted <= 0) {
            converted = MultiByteToWideChar(CP_ACP, 0, source, source_bytes,
                                            wide, (int)bytes);
        }
        wide[converted > 0 ? converted : 0] = L'\0';
        HeapFree(GetProcessHeap(), 0, text);
        text = wide;
    }

    ok = net_config_parse_ini(text, &report->config);
    repair_log(log, L"Loaded network target config: %s", path);
    HeapFree(GetProcessHeap(), 0, text);
    return ok;
}

static int adapter_is_physical(const IP_ADAPTER_ADDRESSES *adapter)
{
    return adapter != NULL &&
           (adapter->IfType == IF_TYPE_ETHERNET_CSMACD ||
            adapter->IfType == IF_TYPE_IEEE80211);
}

static int adapter_rank(const IP_ADAPTER_ADDRESSES *adapter)
{
    if (!adapter_is_physical(adapter) || adapter->OperStatus != IfOperStatusUp ||
        adapter->FirstUnicastAddress == NULL) return -1;
    if (adapter->IfType == IF_TYPE_ETHERNET_CSMACD) return 3;
    if (adapter->IfType == IF_TYPE_IEEE80211) return 2;
    return 1;
}

static ULONG best_route_if_index(const wchar_t *target)
{
    SOCKADDR_IN destination;
    ULONG index = 0;
    if (target == NULL || target[0] == L'\0' || _wcsicmp(target, L"auto") == 0)
        return 0;
    ZeroMemory(&destination, sizeof(destination));
    destination.sin_family = AF_INET;
    if (!parse_ipv4(target, &destination.sin_addr.S_un.S_addr)) return 0;
    if (GetBestInterfaceEx((SOCKADDR *)&destination, &index) != NO_ERROR) return 0;
    return index;
}

static void format_prefix_mask(UINT8 prefix, wchar_t *out, size_t cch)
{
    IN_ADDR address;
    char narrow[INET_ADDRSTRLEN] = {0};
    ULONG mask;
    if (out == NULL || cch == 0) return;
    out[0] = L'\0';
    if (prefix > 32) return;
    mask = prefix == 0 ? 0 : htonl(0xFFFFFFFFUL << (32 - prefix));
    address.S_un.S_addr = mask;
    if (InetNtopA(AF_INET, &address, narrow, sizeof(narrow)) != NULL) {
        MultiByteToWideChar(CP_ACP, 0, narrow, -1, out, (int)cch);
        out[cch - 1] = L'\0';
    }
}

static void fill_adapter_report(NetworkReport *report,
                                const IP_ADAPTER_ADDRESSES *adapter)
{
    IP_ADAPTER_UNICAST_ADDRESS_LH *unicast;
    IP_ADAPTER_DNS_SERVER_ADDRESS_XP *dns;
    IP_ADAPTER_GATEWAY_ADDRESS_LH *gateway_address;
    MIB_IFROW row;
    DWORD admin_status = 0;

    report->if_index = adapter->IfIndex;
    report->adapter_selected = 1;
    report->adapter_wireless = adapter->IfType == IF_TYPE_IEEE80211;
    report->ipv4[0] = L'\0';
    report->mask[0] = L'\0';
    report->gateway[0] = L'\0';
    report->gateway_mac[0] = L'\0';
    report->dhcp_server[0] = L'\0';
    report->dns_servers[0] = L'\0';
    copy_text(report->adapter_name, NET_ADAPTER_CCH, adapter->FriendlyName);
    copy_text(report->adapter_description, NET_ADAPTER_CCH, adapter->Description);
    report->adapter_guid[0] = L'\0';
    if (adapter->AdapterName != NULL) {
        MultiByteToWideChar(CP_ACP, 0, adapter->AdapterName, -1,
                            report->adapter_guid, NET_ADAPTER_CCH);
        report->adapter_guid[NET_ADAPTER_CCH - 1] = L'\0';
    }
    report->mac[0] = L'\0';
    if (adapter->PhysicalAddressLength <= 32) {
        ULONG m;
        for (m = 0; m < adapter->PhysicalAddressLength; ++m) {
            wchar_t octet[4];
            _snwprintf(octet, 4, L"%02X%s", adapter->PhysicalAddress[m],
                       m + 1 < adapter->PhysicalAddressLength ? L"-" : L"");
            wcsncat(report->mac, octet, 63 - wcslen(report->mac));
        }
    }

    format_ipv4(&adapter->Dhcpv4Server, report->dhcp_server, 64);
    report->dhcp_enabled = adapter->Dhcpv4Enabled != 0;
    report->static_address = !report->dhcp_enabled;
    report->evidence.dhcp_enabled = report->dhcp_enabled;
    report->evidence.dhcp_server_found = report->dhcp_server[0] != L'\0' &&
        wcscmp(report->dhcp_server, L"0.0.0.0") != 0;
    report->evidence.adapter_present = 1;
    report->evidence.adapter_enabled = 1;
    ZeroMemory(&row, sizeof(row));
    row.dwIndex = adapter->IfIndex;
    if (GetIfEntry(&row) == NO_ERROR) admin_status = row.dwAdminStatus;
    if (admin_status != 0) {
        report->evidence.adapter_enabled = admin_status != IF_ADMIN_STATUS_DOWN;
    }
    report->evidence.link_connected = adapter->OperStatus == IfOperStatusUp;
    report->evidence.valid_ip = 0;
    report->evidence.apipa = 0;
    report->evidence.ip_conflict = 0;

    for (unicast = adapter->FirstUnicastAddress; unicast != NULL;
         unicast = unicast->Next) {
        wchar_t address[64];
        format_ipv4(&unicast->Address, address, 64);
        if (address[0] == L'\0' || wcscmp(address, L"0.0.0.0") == 0) continue;
        if (wcsncmp(address, L"169.254.", 8) == 0) {
            report->evidence.apipa = 1;
        } else if (report->ipv4[0] == L'\0') {
            copy_text(report->ipv4, 64, address);
            format_prefix_mask(unicast->OnLinkPrefixLength, report->mask, 64);
            report->evidence.valid_ip = 1;
        }
        if (unicast->DadState == IpDadStateDuplicate) {
            report->evidence.ip_conflict = 1;
        }
    }

    report->gateway_count = 0;
    for (gateway_address = adapter->FirstGatewayAddress;
         gateway_address != NULL; gateway_address = gateway_address->Next) {
        wchar_t address[64];
        format_ipv4(&gateway_address->Address, address, 64);
        if (address[0] == L'\0') continue;
        ++report->gateway_count;
        if (report->gateway[0] == L'\0') copy_text(report->gateway, 64, address);
    }
    report->evidence.gateway_configured = report->gateway[0] != L'\0';
    report->evidence.multiple_default_gateways = report->gateway_count > 1;

    for (dns = adapter->FirstDnsServerAddress; dns != NULL; dns = dns->Next) {
        wchar_t server[64];
        wchar_t line[80];
        format_ipv4(&dns->Address, server, 64);
        if (server[0] != L'\0') {
            _snwprintf(line, 80, L"%s%s",
                       report->dns_servers[0] ? L", " : L"", server);
            line[79] = L'\0';
            wcsncat(report->dns_servers, line, 511 - wcslen(report->dns_servers));
        }
    }
}

int network_collect_adapter(NetworkReport *report, RepairContext *log)
{
    ULONG size = 32 * 1024;
    IP_ADAPTER_ADDRESSES *addresses = NULL;
    IP_ADAPTER_ADDRESSES *adapter;
    IP_ADAPTER_ADDRESSES *only_active = NULL;
    IP_ADAPTER_ADDRESSES *ranked = NULL;
    IP_ADAPTER_ADDRESSES *fallback = NULL;
    IP_ADAPTER_ADDRESSES *selected = NULL;
    DWORD result;
    int best_rank = -1;
    int active_count = 0;
    int physical_count = 0;
    ULONG route_index = 0;
    static const wchar_t *route_default = L"223.5.5.5";

    if (report == NULL) return 0;
    report->evidence.adapter_present = 0;
    report->evidence.adapter_enabled = 0;
    report->evidence.link_connected = 0;
    report->evidence.valid_ip = 0;
    report->evidence.apipa = 0;
    report->evidence.ip_conflict = 0;
    report->evidence.gateway_configured = 0;
    report->evidence.dhcp_enabled = 0;
    report->evidence.dhcp_server_found = 0;
    report->evidence.multiple_default_gateways = 0;
    report->evidence.multiple_active_adapters = 0;
    report->evidence.route_nonphysical = 0;
    report->evidence.adapter_query_failed = 0;
    report->if_index = 0;
    report->route_if_index = 0;
    report->route_selection_known = 0;
    report->target_confirmed = 0;
    report->adapter_selected = 0;

    for (int attempt = 0; attempt < 4; ++attempt) {
        addresses = (IP_ADAPTER_ADDRESSES *)HeapAlloc(GetProcessHeap(),
                                                       HEAP_ZERO_MEMORY, size);
        if (addresses == NULL) return 0;
        result = GetAdaptersAddresses(AF_INET,
                                      GAA_FLAG_INCLUDE_GATEWAYS |
                                      GAA_FLAG_INCLUDE_PREFIX,
                                      NULL, addresses, &size);
        if (result != ERROR_BUFFER_OVERFLOW) break;
        HeapFree(GetProcessHeap(), 0, addresses);
        addresses = NULL;
        if (size == 0 || size > 16 * 1024 * 1024) {
            result = ERROR_BUFFER_OVERFLOW;
            break;
        }
    }
    if (result != NO_ERROR || addresses == NULL) {
        repair_log(log, L"GetAdaptersAddresses failed: %lu", result);
        report->evidence.adapter_query_failed = 1;
        if (addresses) HeapFree(GetProcessHeap(), 0, addresses);
        return 0;
    }

    for (adapter = addresses; adapter != NULL; adapter = adapter->Next) {
        wchar_t ipv4[64] = {0};
        wchar_t gateway[64] = {0};
        int rank;
        if (!adapter_is_physical(adapter)) continue;
        if (adapter->FirstUnicastAddress != NULL) {
            format_ipv4(&adapter->FirstUnicastAddress->Address, ipv4, 64);
        }
        format_ipv4(adapter->FirstGatewayAddress ?
                    &adapter->FirstGatewayAddress->Address : NULL, gateway, 64);
        repair_log(log,
                   L"Adapter: %s | %s | if=%lu type=%lu status=%d ipv4=%s gateway=%s dhcp=%d",
                   adapter->FriendlyName ? adapter->FriendlyName : L"",
                   adapter->Description ? adapter->Description : L"",
                   adapter->IfIndex, adapter->IfType, adapter->OperStatus,
                   ipv4, gateway, adapter->Dhcpv4Enabled ? 1 : 0);

        ++physical_count;
        if (fallback == NULL) fallback = adapter;
        if (adapter->OperStatus == IfOperStatusUp) {
            ++active_count;
            only_active = adapter;
        }
        rank = adapter_rank(adapter);
        if (rank > best_rank) {
            best_rank = rank;
            ranked = adapter;
        }
    }

    /* Ask the IPv4 stack which interface would actually route traffic. */
    if (report->config.public_ips[0][0] != L'\0')
        route_index = best_route_if_index(report->config.public_ips[0]);
    if (route_index == 0 && report->config.same_subnet[0] != L'\0')
        route_index = best_route_if_index(report->config.same_subnet);
    if (route_index == 0 && report->config.other_sites[0][0] != L'\0')
        route_index = best_route_if_index(report->config.other_sites[0]);
    if (route_index == 0 && report->config.gateway[0] != L'\0' &&
        _wcsicmp(report->config.gateway, L"auto") != 0)
        route_index = best_route_if_index(report->config.gateway);
    if (route_index == 0) route_index = best_route_if_index(route_default);
    report->route_if_index = route_index;
    report->route_selection_known = route_index != 0;

    if (route_index != 0) {
        for (adapter = addresses; adapter != NULL; adapter = adapter->Next) {
            if (adapter->IfIndex != route_index) continue;
            if (adapter_is_physical(adapter)) {
                selected = adapter;
            } else if (adapter->IfType != IF_TYPE_SOFTWARE_LOOPBACK) {
                report->evidence.route_nonphysical = 1;
                repair_log(log,
                           L"Route if=%lu uses non-physical interface type=%lu (%s)",
                           route_index, adapter->IfType,
                           adapter->FriendlyName ? adapter->FriendlyName : L"");
            }
            break;
        }
    }
    if (selected == NULL && active_count == 1) selected = only_active;
    if (selected == NULL && ranked != NULL) selected = ranked;
    if (selected == NULL) selected = fallback;

    if (selected != NULL) {
        fill_adapter_report(report, selected);
        report->target_confirmed = net_target_is_confirmed(
            report->if_index, route_index, physical_count, active_count,
            selected == only_active);
        repair_log(log,
                   L"Selected adapter if=%lu; route_if=%lu route_known=%d confirmed=%d active=%d physical=%d",
                   report->if_index, route_index, report->route_selection_known,
                   report->target_confirmed, active_count, physical_count);
        repair_log(log,
                   L"Selected details: MAC=%s IPv4=%s mask=%s gateway=%s DHCP=%d server=%s DNS=%s",
                   report->mac, report->ipv4, report->mask, report->gateway,
                   report->dhcp_enabled, report->dhcp_server, report->dns_servers);
    }
    report->evidence.multiple_active_adapters = active_count > 1;
    HeapFree(GetProcessHeap(), 0, addresses);
    return selected != NULL;
}

static int dns_resolve(const wchar_t *host, const wchar_t *server,
                       DNS_STATUS *query_status)
{
    DNS_RECORDW *records = NULL;
    DNS_STATUS status;
    IP4_ARRAY servers;
    IP4_ARRAY *server_list = NULL;
    IPAddr address = 0;
    DWORD options = DNS_QUERY_BYPASS_CACHE | DNS_QUERY_NO_HOSTS_FILE |
                    DNS_QUERY_NO_NETBT;

    if (query_status != NULL) *query_status = ERROR_INVALID_PARAMETER;
    if (host == NULL || host[0] == L'\0') return 0;
    if (server != NULL && server[0] != L'\0') {
        if (!parse_ipv4(server, &address)) return 0;
        ZeroMemory(&servers, sizeof(servers));
        servers.AddrCount = 1;
        servers.AddrArray[0] = address;
        server_list = &servers;
    }
    status = DnsQuery_W(host, DNS_TYPE_A, options, server_list,
                        &records, NULL);
    if (query_status != NULL) *query_status = status;
    if (records != NULL) DnsRecordListFree(records, DnsFreeRecordList);
    return status == ERROR_SUCCESS;
}

static int parse_url(const wchar_t *url, wchar_t *host, size_t host_cch,
                     INTERNET_PORT *port, int *secure, wchar_t *path,
                     size_t path_cch)
{
    URL_COMPONENTS parts;
    ZeroMemory(&parts, sizeof(parts));
    parts.dwStructSize = sizeof(parts);
    parts.lpszHostName = host;
    parts.dwHostNameLength = (DWORD)host_cch;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = (DWORD)path_cch;
    host[0] = L'\0';
    path[0] = L'\0';
    if (!WinHttpCrackUrl(url, 0, 0, &parts)) return 0;
    *port = parts.nPort;
    *secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
    return host[0] != L'\0';
}

static int https_get(const wchar_t *url, int timeout_ms, DWORD *error)
{
    wchar_t host[256];
    wchar_t path[1024];
    INTERNET_PORT port;
    int secure;
    HINTERNET session = NULL;
    HINTERNET connection = NULL;
    HINTERNET request = NULL;
    BOOL ok;
    DWORD status = 0;
    DWORD size = sizeof(status);
    int result = 0;
    wchar_t proxy[1024] = {0};
    wchar_t proxy_bypass[1024] = {0};

    if (!parse_url(url, host, 256, &port, &secure, path, 1024)) {
        if (error) *error = ERROR_INVALID_PARAMETER;
        return 0;
    }
    {
        OSVERSIONINFOEXW version;
        DWORD access_type = WINHTTP_ACCESS_TYPE_DEFAULT_PROXY;
        ZeroMemory(&version, sizeof(version));
        version.dwOSVersionInfoSize = sizeof(version);
        if (GetVersionExW((OSVERSIONINFOW *)&version) &&
            (version.dwMajorVersion > 6 ||
             (version.dwMajorVersion == 6 && version.dwMinorVersion >= 3))) {
            access_type = WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY;
        } else {
            WINHTTP_CURRENT_USER_IE_PROXY_CONFIG ie_proxy;
            ZeroMemory(&ie_proxy, sizeof(ie_proxy));
            if (WinHttpGetIEProxyConfigForCurrentUser(&ie_proxy)) {
                if (ie_proxy.lpszProxy != NULL && ie_proxy.lpszProxy[0] != L'\0') {
                    wcsncpy(proxy, ie_proxy.lpszProxy, 1023);
                    proxy[1023] = L'\0';
                    if (ie_proxy.lpszProxyBypass != NULL) {
                        wcsncpy(proxy_bypass, ie_proxy.lpszProxyBypass, 1023);
                        proxy_bypass[1023] = L'\0';
                    }
                    access_type = WINHTTP_ACCESS_TYPE_NAMED_PROXY;
                }
                if (ie_proxy.lpszAutoConfigUrl != NULL) {
                    GlobalFree(ie_proxy.lpszAutoConfigUrl);
                }
                if (ie_proxy.lpszProxy != NULL) GlobalFree(ie_proxy.lpszProxy);
                if (ie_proxy.lpszProxyBypass != NULL)
                    GlobalFree(ie_proxy.lpszProxyBypass);
            }
        }
        session = WinHttpOpen(L"ITDesktopToolbox/2.0", access_type,
                              access_type == WINHTTP_ACCESS_TYPE_NAMED_PROXY
                                  ? proxy : WINHTTP_NO_PROXY_NAME,
                              access_type == WINHTTP_ACCESS_TYPE_NAMED_PROXY
                                  ? proxy_bypass : WINHTTP_NO_PROXY_BYPASS, 0);
        if (session == NULL && access_type != WINHTTP_ACCESS_TYPE_DEFAULT_PROXY) {
            session = WinHttpOpen(L"ITDesktopToolbox/2.0",
                                  WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                  WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        }
    }
    if (session == NULL) {
        if (error) *error = GetLastError();
        return 0;
    }
    WinHttpSetTimeouts(session, timeout_ms, timeout_ms, timeout_ms, timeout_ms);
    connection = WinHttpConnect(session, host, port, 0);
    if (connection == NULL) goto done;
    request = WinHttpOpenRequest(connection, L"HEAD",
                                 path[0] ? path : L"/", NULL,
                                 WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                 secure ? WINHTTP_FLAG_SECURE : 0);
    if (request == NULL) goto done;
    ok = WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (!ok || !WinHttpReceiveResponse(request, NULL)) goto done;
    if (!WinHttpQueryHeaders(request,
                             WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &size,
                             WINHTTP_NO_HEADER_INDEX)) goto done;
    /* Any HTTP status proves DNS/TCP/TLS/HTTP transport worked. */
    result = status >= 100 && status <= 599;
    if (error) *error = status;

done:
    if (!result && error && *error == 0) *error = GetLastError();
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    if (session) WinHttpCloseHandle(session);
    return result;
}

typedef struct ToolboxProxyInfo {
    DWORD access_type;
    wchar_t *proxy;
    wchar_t *proxy_bypass;
} ToolboxProxyInfo;

typedef BOOL (WINAPI *InternetQueryOptionFn)(HANDLE, DWORD, LPVOID, LPDWORD);

static void collect_proxy(NetworkReport *report, RepairContext *log)
{
    HMODULE wininet = LoadLibraryW(L"wininet.dll");
    InternetQueryOptionFn query = NULL;
    DWORD size = 0;
    const DWORD option_proxy = 38;
    const DWORD open_type_proxy = 3;

    if (wininet != NULL) {
        query = (InternetQueryOptionFn)(void *)GetProcAddress(
            wininet, "InternetQueryOptionW");
    }
    if (query != NULL && !query(NULL, option_proxy, NULL, &size) &&
        GetLastError() == ERROR_INSUFFICIENT_BUFFER && size > 0) {
        ToolboxProxyInfo *proxy =
            (ToolboxProxyInfo *)HeapAlloc(GetProcessHeap(), 0, size);
        if (proxy != NULL && query(NULL, option_proxy, proxy, &size)) {
            report->evidence.proxy_enabled = proxy->access_type == open_type_proxy;
            report->evidence.proxy_auto_config = proxy->access_type != open_type_proxy &&
                proxy->proxy != NULL && proxy->proxy[0] != L'\0' &&
                (wcsstr(proxy->proxy, L"://") != NULL ||
                 wcsstr(proxy->proxy, L".pac") != NULL);
            repair_log(log, L"WinINET proxy access type=%lu; proxy=%s",
                       proxy->access_type, proxy->proxy ? proxy->proxy : L"");
        }
        if (proxy != NULL) HeapFree(GetProcessHeap(), 0, proxy);
    }
    if (wininet != NULL) FreeLibrary(wininet);
}

static void probe_gateway_arp(NetworkReport *report, RepairContext *log)
{
    IPAddr destination;
    unsigned char mac[32] = {0};
    ULONG length = sizeof(mac);
    DWORD result;
    wchar_t text[64] = {0};
    ULONG i;
    size_t used = 0;

    report->gateway_mac[0] = L'\0';
    if (report->gateway[0] == L'\0' || !parse_ipv4(report->gateway, &destination))
        return;
    result = SendARP(destination, 0, mac, &length);
    repair_log(log, L"SendARP gateway=%s result=%lu length=%lu",
               report->gateway, result, length);
    if (result != NO_ERROR || length == 0 || length > 32) return;
    for (i = 0; i < length && used + 4 < 64; ++i) {
        int written = _snwprintf(text + used, 64 - used, L"%02X%s", mac[i],
                                 i + 1 < length ? L"-" : L"");
        if (written <= 0) break;
        used += (size_t)written;
    }
    copy_text(report->gateway_mac, 64, text);
}

void network_probe(NetworkReport *report, RepairContext *log)
{
    int reachable = 0;
    int any = 0;
    int ok;
    int i;

    if (report == NULL) return;
    collect_proxy(report, log);
    probe_gateway_arp(report, log);
    report->evidence.gateway_configured = report->gateway[0] != L'\0';
    if (report->config.gateway[0] == L'\0') {
        report->evidence.gateway_probe_enabled = 0;
    } else if (_wcsicmp(report->config.gateway, L"auto") == 0) {
        report->evidence.gateway_probe_enabled = report->gateway[0] != L'\0';
        if (report->gateway[0] != L'\0') {
            log_ping(log, L"gateway", report->gateway,
                     report->config.ping_timeout_ms, &reachable);
            report->evidence.gateway_reachable = reachable;
        }
    } else {
        report->evidence.gateway_probe_enabled = 1;
        log_ping(log, L"configured gateway target", report->config.gateway,
                 report->config.ping_timeout_ms, &reachable);
        report->evidence.gateway_reachable = reachable;
    }
    if (report->config.same_subnet[0] != L'\0') {
        report->evidence.same_subnet_configured = 1;
        log_ping(log, L"same-subnet reference", report->config.same_subnet,
                 report->config.ping_timeout_ms, &reachable);
        report->evidence.same_subnet_reachable = reachable;
    }
    for (i = 0; i < 2; ++i) {
        if (report->config.other_sites[i][0] != L'\0') {
            report->evidence.other_sites_configured = 1;
            log_ping(log, L"other-site reference", report->config.other_sites[i],
                     report->config.ping_timeout_ms, &ok);
            report->evidence.other_site_tested[i] = 1;
            report->evidence.other_site_reachable[i] = ok;
            if (ok) report->evidence.other_sites_reachable = 1;
        }
    }
    for (i = 0; i < NET_MAX_TARGETS; ++i) {
        if (report->config.public_ips[i][0] != L'\0') {
            report->evidence.public_ip_configured = 1;
            log_ping(log, L"public IP", report->config.public_ips[i],
                     report->config.ping_timeout_ms, &ok);
            if (ok) report->evidence.public_ip_reachable = 1;
        }
    }

    for (i = 0; i < NET_MAX_TARGETS; ++i) {
        const wchar_t *dns = report->config.dns_servers[i];
        if (dns[0] != L'\0' && report->config.dns_resolve_name[0] != L'\0') {
            DNS_STATUS status = 0;
            report->evidence.dns_configured = 1;
            report->evidence.internal_dns_tested = 1;
            any = dns_resolve(report->config.dns_resolve_name, dns, &status);
            repair_log(log, L"Internal DNS query server=%s name=%s: ok=%d status=%ld",
                       dns, report->config.dns_resolve_name, any, status);
            repair_progress(log, L"正在向内网 DNS %s 查询 ...", dns);
            if (any) {
                report->evidence.internal_dns_ok = 1;
            } else {
                log_ping(log, L"configured DNS (ICMP clue only)", dns,
                         report->config.ping_timeout_ms, &ok);
            }
        }
    }
    if (report->config.dns_resolve_name[0] != L'\0') {
        DNS_STATUS status = 0;
        report->evidence.dns_tested = 1;
        any = dns_resolve(report->config.dns_resolve_name, NULL, &status);
        repair_log(log, L"System DNS resolve %s: ok=%d status=%ld",
                   report->config.dns_resolve_name, any, status);
        if (any) report->evidence.dns_resolution_ok = 1;
    }
    for (i = 0; i < NET_MAX_TARGETS; ++i) {
        const wchar_t *url = report->config.https_urls[i];
        DWORD error = 0;
        if (url[0] == L'\0') continue;
        report->evidence.https_configured = 1;
        ok = https_get(url, report->config.ping_timeout_ms * 2, &error);
        repair_log(log, L"HTTPS %s: transport_ok=%d status/error=%lu",
                   url, ok, error);
        repair_progress(log, L"正在检测 HTTPS 网站：%s", url);
        if (ok) report->evidence.https_reachable = 1;
    }
    if (report->dns_servers[0] != L'\0') report->evidence.dns_configured = 1;
    net_policy_evaluate(&report->evidence, &report->conclusion);
    report->diagnosis_completed = 1;
    report->diagnosis_current = 1;
}

int network_save_text_report(NetworkReport *r, RepairContext *log,
                             const wchar_t *path)
{
    FILE *file = NULL;
    errno_t error;
    SYSTEMTIME now;
    wchar_t computer[MAX_PATH + 1] = {0};
    DWORD computer_size = MAX_PATH;
    if (r == NULL || path == NULL) return ERROR_INVALID_PARAMETER;
    error = _wfopen_s(&file, path, L"w, ccs=UTF-8");
    if (error != 0 || file == NULL) return error ? error : ERROR_OPEN_FAILED;

    GetLocalTime(&now);
    if (!GetComputerNameW(computer, &computer_size)) wcscpy(computer, L"unknown");
    fwprintf(file, L"IT Desktop Toolbox - Network Diagnostic Report\r\n");
    fwprintf(file, L"Time: %04u-%02u-%02u %02u:%02u:%02u; Computer: %s\r\n",
             now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute,
             now.wSecond, computer);
    if (r->diagnosis_completed && !r->diagnosis_current) {
        fwprintf(file, L"WARNING: adapter information was refreshed after a repair, but diagnostic probes are stale. Run diagnosis again.\r\n");
    }
    fwprintf(file, L"Conclusion%s: %s\r\n",
             r->diagnosis_completed && !r->diagnosis_current
                 ? L" (STALE - run diagnosis again)" : L"",
             r->diagnosis_completed
                 ? net_primary_text(r->conclusion.primary)
                 : L"尚未完成诊断，请返回工具点击“开始诊断”。");
    fwprintf(file, L"Findings: 0x%08X\r\n\r\n", r->conclusion.findings);
    fwprintf(file, L"Adapter: %s\r\nDescription: %s\r\nGUID: %s\r\n",
             r->adapter_name, r->adapter_description, r->adapter_guid);
    fwprintf(file, L"MAC: %s\r\nIPv4: %s\r\nMask: %s\r\nGateway: %s\r\nGateway ARP MAC: %s\r\n",
             r->mac, r->ipv4, r->mask, r->gateway, r->gateway_mac);
    fwprintf(file, L"Interface index: %lu; route index: %lu; target confirmed: %d\r\n",
             r->if_index, r->route_if_index, r->target_confirmed);
    fwprintf(file, L"DHCP enabled: %d; DHCP server: %s\r\n",
             r->dhcp_enabled, r->dhcp_server);
    fwprintf(file, L"DNS: %s\r\n\r\n", r->dns_servers);
    fwprintf(file, L"Targets:\r\n gateway=%s same_subnet=%s\r\n",
             r->config.gateway, r->config.same_subnet);
    fwprintf(file, L" other1=%s tested=%d reachable=%d; other2=%s tested=%d reachable=%d\r\n",
             r->config.other_sites[0], r->evidence.other_site_tested[0],
             r->evidence.other_site_reachable[0], r->config.other_sites[1],
             r->evidence.other_site_tested[1], r->evidence.other_site_reachable[1]);
    for (int i = 0; i < NET_MAX_TARGETS; ++i) {
        fwprintf(file, L" public%d=%s dns%d=%s https%d=%s\r\n", i + 1,
                 r->config.public_ips[i], r->config.dns_servers[i],
                 r->config.https_urls[i]);
    }
    fwprintf(file, L"\r\nEvidence:\r\n");
    fwprintf(file,
             L"present=%d enabled=%d link=%d valid_ip=%d apipa=%d conflict=%d\r\n"
             L"gateway_configured=%d gateway_reachable=%d\r\n"
             L"same_configured=%d same_reachable=%d other_configured=%d other_reachable=%d\r\n"
             L"public_configured=%d public_reachable=%d\r\n"
             L"dns_configured=%d dns_tested=%d dns_resolution=%d internal_dns_tested=%d internal_dns_ok=%d\r\n"
             L"https_configured=%d https_reachable=%d proxy=%d multi_adapters=%d\r\n",
             r->evidence.adapter_present, r->evidence.adapter_enabled,
             r->evidence.link_connected, r->evidence.valid_ip,
             r->evidence.apipa, r->evidence.ip_conflict,
             r->evidence.gateway_configured, r->evidence.gateway_reachable,
             r->evidence.same_subnet_configured, r->evidence.same_subnet_reachable,
             r->evidence.other_sites_configured, r->evidence.other_sites_reachable,
             r->evidence.public_ip_configured, r->evidence.public_ip_reachable,
             r->evidence.dns_configured, r->evidence.dns_tested,
             r->evidence.dns_resolution_ok, r->evidence.internal_dns_tested,
             r->evidence.internal_dns_ok, r->evidence.https_configured,
             r->evidence.https_reachable, r->evidence.proxy_enabled,
             r->evidence.multiple_active_adapters);
    if (log != NULL && log->log_path[0] != L'\0') {
        fwprintf(file, L"\r\nFull log: %s\r\n", log->log_path);
    }
    fclose(file);
    return ERROR_SUCCESS;
}

void network_write_summary(NetworkReport *report, RepairContext *log)
{
    NetEvidence *e;
    if (report == NULL || log == NULL) return;
    e = &report->evidence;
    repair_summary(log, L"结论：%s", net_primary_text(report->conclusion.primary));
    switch (report->conclusion.scope) {
    case NET_SCOPE_THIS_PC_ONLY:
        repair_summary(log, L"影响范围：当前证据更偏向本机，但仍需检查网线、交换机端口和驱动。");
        break;
    case NET_SCOPE_LOCAL_SEGMENT:
        repair_summary(log, L"影响范围：可能涉及本机到接入交换机/本网段；没有其他电脑或机房数据，不能断定具体楼层或端口。");
        break;
    case NET_SCOPE_MULTIPLE_SEGMENTS:
        repair_summary(log, L"影响范围：已配置的其他内网参考目标均不可达，需机房检查核心、路由、VLAN 或这些目标共同依赖的接入设备。");
        break;
    case NET_SCOPE_INTRANET_REFERENCE:
        repair_summary(log, L"影响范围：只有部分其他内网参考目标不可达，可能涉及某一楼层/冲突域、路由或该目标主机；不能据此断定全集团或核心故障。");
        break;
    case NET_SCOPE_PUBLIC_INTERNET:
        repair_summary(log, L"影响范围：内网基础连通正常而公网探测失败，可能涉及出口、运营商或访问策略；需结合其他部门和机房线路状态确认。");
        break;
    default:
        repair_summary(log, L"影响范围：未配置其他楼层/公司的对照目标，无法判断是单机、某个冲突域还是全集团故障。");
        break;
    }

    if (report->adapter_selected) {
        repair_summary(log, L"网卡：%s（%s）；IP=%s；网关=%s；MAC 等详细信息见日志。",
                       report->adapter_name, report->adapter_description,
                       report->ipv4[0] ? report->ipv4 : L"无",
                       report->gateway[0] ? report->gateway : L"无");
    } else {
        repair_summary(log, L"未找到可用的有线网卡；请检查网卡驱动、BIOS/设备管理器或无线连接。");
    }
    if (e->apipa && !e->valid_ip) {
        repair_summary(log, L"电脑没有可用的正常 IPv4，只有 169.254 自动地址：通常表示未联系到 DHCP 服务器。可能是本机设置、网线/端口、VLAN 或 DHCP 服务，不能仅凭这一点判定电脑坏了。");
    } else if (e->apipa) {
        repair_summary(log, L"网卡同时存在 169.254 自动地址和正常 IPv4；该自动地址可能来自未使用的地址项，不单独作为断网原因。");
    }
    if (e->ip_conflict) {
        repair_summary(log, L"系统报告地址冲突/重复：可能是本机静态地址、另一台电脑私设 IP 或 DHCP 地址池冲突。请保留 IP、MAC 和时间，由机房核对 ARP 表，不要自行改成其他地址。");
    }
    if (e->gateway_configured && !e->gateway_reachable &&
        !e->https_reachable && !e->public_ip_reachable) {
        repair_summary(log, L"网关 ICMP 无应答只是线索：可能是禁 ping、本机接入问题、VLAN/网关故障；需结合同网段参考目标、ARP 和机房端口表判断。");
    }
    if (e->multiple_default_gateways) {
        repair_summary(log, L"当前网卡存在多个网关地址，可能导致路由选路异常；程序不会自动删除路由，请把完整路由表交给 IT。");
    }
    if (e->multiple_active_adapters) {
        repair_summary(log, L"检测到多个活动物理/无线网卡。请确认当前故障连接；未确认路由出口时，本工具不会直接续订 DHCP 或重启所选网卡。");
    }
    if (e->route_nonphysical) {
        repair_summary(log, L"默认路由指向 VPN、虚拟或其他非物理接口。公网探测可能走加密/虚拟网络，不能代表故障有线网段；请先断开无关 VPN/虚拟网卡后重新诊断。");
    }
    if (e->dns_tested && !e->dns_resolution_ok) {
        repair_summary(log, L"系统 DNS 解析未通过：请核对网卡 DNS 与公司 DNS 服务；可尝试刷新 DNS 缓存，但不要在未确认的情况下改成公共 DNS。");
        if (e->internal_dns_tested && e->internal_dns_ok) {
            repair_summary(log, L"指定的内网 DNS 能正确应答，但系统查询失败：更像本机 DNS 配置、缓存或查询策略问题，而不是该 DNS 服务器整体宕机。");
        }
    }
    if (e->proxy_enabled) {
        repair_summary(log, L"检测到系统代理设置。HTTPS 失败时请同时核对代理、PAC/WPAD、证书和访问策略；程序不会关闭代理。");
    }
    if (report->adapter_selected) {
        repair_summary(log, L"交接信息：本机 MAC=%s；IPv4=%s；掩码=%s；网关=%s（ARP MAC=%s）；DHCP 服务器=%s；DNS=%s。",
                       report->mac, report->ipv4, report->mask, report->gateway,
                       report->gateway_mac[0] ? report->gateway_mac : L"未获取",
                       report->dhcp_server, report->dns_servers);
    }
    repair_summary(log, L"机房交接：请网络管理员根据本机 MAC、IP、网关和探测时间查询交换机 MAC 表、接入端口、VLAN 及上联状态；本工具没有机房写入权限。");
}
