#include "../src/net_policy.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void expect_int(const char *name, int actual, int expected)
{
    if (actual != expected) {
        fprintf(stderr, "FAIL %s: got %d expected %d\n", name, actual, expected);
        ++failures;
    } else {
        printf("PASS %s\n", name);
    }
}

static NetEvidence healthy(void)
{
    NetEvidence e;
    memset(&e, 0, sizeof(e));
    e.adapter_present = 1;
    e.adapter_enabled = 1;
    e.link_connected = 1;
    e.valid_ip = 1;
    e.dhcp_enabled = 1;
    e.dhcp_server_found = 1;
    e.gateway_configured = 1;
    e.gateway_probe_enabled = 1;
    e.gateway_reachable = 1;
    e.public_ip_configured = 1;
    e.public_ip_reachable = 1;
    e.dns_configured = 1;
    e.dns_tested = 1;
    e.dns_resolution_ok = 1;
    e.https_configured = 1;
    e.https_reachable = 1;
    return e;
}

static void evaluate(const char *name, NetEvidence *e, NetPrimary primary,
                     NetScope scope, unsigned int finding)
{
    NetConclusion c;
    net_policy_evaluate(e, &c);
    expect_int(name, c.primary, primary);
    expect_int("  scope", c.scope, scope);
    if (finding != 0) {
        expect_int("  expected finding bit", (c.findings & finding) != 0, 1);
    }
}

int main(void)
{
    NetConfig config;
    NetEvidence e;
    const wchar_t *ini =
        L"; comment\n"
        L"[Targets]\r\n"
        L"Gateway = 10.20.1.1 \r\n"
        L"SameSubnetReference=10.20.1.254\n"
        L"OtherSiteReference1=10.30.1.1\n"
        L"OtherSiteReference2=10.40.1.1\n"
        L"PublicIP1=223.5.5.5\n"
        L"PublicIP2=114.114.114.114\n"
        L"InternalDNS1=10.20.0.53\n"
        L"HTTPS1=https://www.example.com\n"
        L"PingTimeoutMs=1500\n"
        L"UnknownKey=ignored\n";

    net_config_defaults(&config);
    expect_int("default public IP present", config.public_ips[0][0] != 0, 1);
    expect_int("default timeout sane", config.ping_timeout_ms >= 500, 1);
    expect_int("parse ini", net_config_parse_ini(ini, &config), 1);
    expect_int("gateway trimmed", wcscmp(config.gateway, L"10.20.1.1") == 0, 1);
    expect_int("same subnet parsed",
               wcscmp(config.same_subnet, L"10.20.1.254") == 0, 1);
    expect_int("other site 1 parsed",
               wcscmp(config.other_sites[0], L"10.30.1.1") == 0, 1);
    expect_int("other site 2 parsed",
               wcscmp(config.other_sites[1], L"10.40.1.1") == 0, 1);
    expect_int("public IP 2 parsed",
               wcscmp(config.public_ips[1], L"114.114.114.114") == 0, 1);
    expect_int("DNS parsed",
               wcscmp(config.dns_servers[0], L"10.20.0.53") == 0, 1);
    expect_int("URL parsed",
               wcscmp(config.https_urls[0], L"https://www.example.com") == 0, 1);
    expect_int("timeout parsed", config.ping_timeout_ms, 1500);

    net_config_defaults(&config);
    expect_int("empty ini keeps defaults",
               net_config_parse_ini(L"", &config), 1);
    expect_int("invalid timeout falls back",
               net_config_parse_ini(L"[Targets]\nPingTimeoutMs=1\n", &config), 1);
    expect_int("invalid timeout bounded", config.ping_timeout_ms >= 500, 1);

    expect_int("route match confirms repair target",
               net_target_is_confirmed(1, 1, 2, 2, 0), 1);
    expect_int("single adapter confirms when route unavailable",
               net_target_is_confirmed(1, 0, 1, 1, 1), 1);
    expect_int("single active physical adapter confirms without route",
               net_target_is_confirmed(1, 0, 2, 1, 1), 1);
    expect_int("virtual route mismatch blocks physical adapter repair",
               net_target_is_confirmed(2, 1, 1, 1, 1), 0);
    expect_int("multiple active adapters without route are ambiguous",
               net_target_is_confirmed(2, 0, 2, 2, 0), 0);

    expect_int("helper accepts ProgramData log",
               net_helper_log_path_allowed(
                   L"C:\\ProgramData\\PrinterRepair\\Logs\\repair_1.log",
                   L"C:\\ProgramData", L"C:\\Temp"), 1);
    expect_int("helper accepts fallback temp log",
               net_helper_log_path_allowed(
                   L"C:\\Users\\a\\AppData\\Local\\Temp\\PrinterRepair_1.log",
                   L"C:\\ProgramData", L"C:\\Users\\a\\AppData\\Local\\Temp"), 1);
    expect_int("helper rejects arbitrary system file",
               net_helper_log_path_allowed(
                   L"C:\\Windows\\System32\\drivers\\etc\\hosts",
                   L"C:\\ProgramData", L"C:\\Temp"), 0);
    expect_int("helper rejects traversal outside log directory",
               net_helper_log_path_allowed(
                   L"C:\\ProgramData\\PrinterRepair\\Logs\\..\\..\\evil.log",
                   L"C:\\ProgramData", L"C:\\Temp"), 0);
    expect_int("helper rejects nested log path",
               net_helper_log_path_allowed(
                   L"C:\\ProgramData\\PrinterRepair\\Logs\\sub\\repair_1.log",
                   L"C:\\ProgramData", L"C:\\Temp"), 0);
    expect_int("helper rejects non-log suffix",
               net_helper_log_path_allowed(
                   L"C:\\ProgramData\\PrinterRepair\\Logs\\repair_1.txt",
                   L"C:\\ProgramData", L"C:\\Temp"), 0);
    expect_int("helper rejects prefix lookalike directory",
               net_helper_log_path_allowed(
                   L"C:\\ProgramData\\PrinterRepair\\LogsEvil\\repair_1.log",
                   L"C:\\ProgramData", L"C:\\Temp"), 0);

    e = healthy();
    evaluate("fully healthy", &e, NET_PRIMARY_ONLINE, NET_SCOPE_UNKNOWN, 0);

    e = healthy();
    e.adapter_query_failed = 1;
    e.public_ip_reachable = 0;
    e.https_reachable = 0;
    evaluate("adapter enumeration failure is not a missing cable",
             &e, NET_PRIMARY_UNKNOWN, NET_SCOPE_UNKNOWN,
             NET_FINDING_ADAPTER_QUERY_FAIL);

    e = healthy();
    e.adapter_query_failed = 1;
    evaluate("working HTTPS remains positive despite adapter query failure",
             &e, NET_PRIMARY_ONLINE, NET_SCOPE_UNKNOWN,
             NET_FINDING_ADAPTER_QUERY_FAIL);

    e = healthy();
    e.proxy_auto_config = 1;
    evaluate("PAC/WPAD is reported as a proxy clue",
             &e, NET_PRIMARY_ONLINE, NET_SCOPE_UNKNOWN,
             NET_FINDING_PROXY);

    e = healthy();
    e.link_connected = 0;
    e.gateway_reachable = 0;
    evaluate("cable disconnected", &e, NET_PRIMARY_LOCAL_LINK,
             NET_SCOPE_THIS_PC_ONLY, NET_FINDING_LINK_DOWN);

    e = healthy();
    e.adapter_enabled = 0;
    evaluate("adapter disabled", &e, NET_PRIMARY_LOCAL_LINK,
             NET_SCOPE_THIS_PC_ONLY, NET_FINDING_ADAPTER_DISABLED);

    e = healthy();
    e.valid_ip = 0;
    e.apipa = 1;
    e.dhcp_server_found = 0;
    evaluate("APIPA without DHCP", &e, NET_PRIMARY_DHCP,
             NET_SCOPE_LOCAL_SEGMENT, NET_FINDING_APIPA | NET_FINDING_DHCP_NO_SERVER);

    e = healthy();
    e.apipa = 1;
    evaluate("secondary APIPA does not erase a valid working address",
             &e, NET_PRIMARY_ONLINE, NET_SCOPE_UNKNOWN,
             NET_FINDING_APIPA);

    e = healthy();
    e.ip_conflict = 1;
    evaluate("IP conflict", &e, NET_PRIMARY_IP_CONFLICT,
             NET_SCOPE_LOCAL_SEGMENT, 0);

    e = healthy();
    e.gateway_configured = 0;
    e.public_ip_reachable = 0;
    e.https_reachable = 0;
    evaluate("missing default gateway", &e, NET_PRIMARY_LOCAL_CONFIG,
             NET_SCOPE_THIS_PC_ONLY, NET_FINDING_NO_GATEWAY);

    e = healthy();
    e.gateway_reachable = 0;
    e.public_ip_reachable = 0;
    e.https_reachable = 0;
    e.dns_resolution_ok = 0;
    e.same_subnet_configured = 1;
    e.same_subnet_reachable = 0;
    evaluate("gateway and peer unreachable", &e, NET_PRIMARY_GATEWAY_ACCESS,
             NET_SCOPE_LOCAL_SEGMENT,
             NET_FINDING_GATEWAY_NO_REPLY | NET_FINDING_SAME_SUBNET_NO_REPLY);

    e = healthy();
    e.gateway_reachable = 1;
    e.public_ip_reachable = 0;
    e.https_reachable = 0;
    e.other_sites_configured = 1;
    e.other_sites_reachable = 0;
    evaluate("gateway works other site fails", &e, NET_PRIMARY_INTRANET_CORE,
             NET_SCOPE_MULTIPLE_SEGMENTS, NET_FINDING_INTRANET_OUTAGE);

    e = healthy();
    e.public_ip_reachable = 0;
    e.https_reachable = 0;
    evaluate("public IPs fail with intranet healthy", &e,
             NET_PRIMARY_EGRESS_OR_POLICY, NET_SCOPE_PUBLIC_INTERNET,
             NET_FINDING_PUBLIC_IP_FAIL);

    e = healthy();
    e.dns_resolution_ok = 0;
    e.https_reachable = 0;
    evaluate("DNS failure", &e, NET_PRIMARY_DNS, NET_SCOPE_UNKNOWN,
             NET_FINDING_DNS_FAIL);

    e = healthy();
    e.dns_resolution_ok = 1;
    e.https_reachable = 0;
    e.proxy_enabled = 1;
    evaluate("HTTPS failure with proxy", &e, NET_PRIMARY_PROXY_OR_HTTPS,
             NET_SCOPE_UNKNOWN, NET_FINDING_HTTPS_FAIL | NET_FINDING_PROXY);

    e = healthy();
    e.multiple_default_gateways = 1;
    {
        NetConclusion c;
        net_policy_evaluate(&e, &c);
        expect_int("multiple gateways flagged",
                   (c.findings & NET_FINDING_MULTI_GATEWAY) != 0, 1);
    }

    e = healthy();
    e.dhcp_server_found = 0;
    evaluate("missing DHCP server field does not erase working connectivity",
             &e, NET_PRIMARY_ONLINE, NET_SCOPE_UNKNOWN, 0);

    e = healthy();
    e.gateway_reachable = 0;
    evaluate("ICMP gateway block does not override working HTTPS",
             &e, NET_PRIMARY_ONLINE, NET_SCOPE_UNKNOWN,
             NET_FINDING_GATEWAY_NO_REPLY);

    e = healthy();
    e.dns_resolution_ok = 0;
    evaluate("working HTTPS outranks a failed DNS check",
             &e, NET_PRIMARY_ONLINE, NET_SCOPE_UNKNOWN,
             NET_FINDING_DNS_FAIL);

    e = healthy();
    e.multiple_active_adapters = 1;
    evaluate("multiple active adapters are visible but do not erase connectivity",
             &e, NET_PRIMARY_ONLINE, NET_SCOPE_UNKNOWN,
             NET_FINDING_MULTIPLE_ADAPTERS);

    e = healthy();
    e.dns_resolution_ok = 0;
    e.https_reachable = 0;
    e.public_ip_reachable = 1;
    e.internal_dns_tested = 1;
    e.internal_dns_ok = 1;
    evaluate("system DNS differs from an explicitly working internal DNS",
             &e, NET_PRIMARY_DNS, NET_SCOPE_UNKNOWN,
             NET_FINDING_DNS_FAIL | NET_FINDING_DNS_CLIENT_MISMATCH);

    e = healthy();
    e.gateway_configured = 0;
    evaluate("public connectivity outranks missing gateway collection",
             &e, NET_PRIMARY_ONLINE, NET_SCOPE_UNKNOWN,
             NET_FINDING_NO_GATEWAY);

    e = healthy();
    e.gateway_reachable = 0;
    e.public_ip_reachable = 0;
    e.https_reachable = 0;
    e.same_subnet_configured = 1;
    e.same_subnet_reachable = 1;
    evaluate("same-subnet peer does not prove gateway routing",
             &e, NET_PRIMARY_GATEWAY_ACCESS, NET_SCOPE_UNKNOWN,
             NET_FINDING_GATEWAY_NO_REPLY);

    e = healthy();
    e.gateway_reachable = 0;
    e.public_ip_reachable = 0;
    e.https_reachable = 0;
    e.same_subnet_configured = 1;
    e.same_subnet_reachable = 1;
    e.other_sites_configured = 1;
    e.other_sites_reachable = 1;
    e.other_site_tested[0] = 1;
    e.other_site_reachable[0] = 1;
    evaluate("gateway ICMP block does not hide working internal routing",
             &e, NET_PRIMARY_EGRESS_OR_POLICY, NET_SCOPE_PUBLIC_INTERNET,
             NET_FINDING_GATEWAY_NO_REPLY);

    e = healthy();
    e.gateway_reachable = 0;
    e.same_subnet_configured = 1;
    e.same_subnet_reachable = 1;
    e.other_sites_configured = 1;
    e.other_sites_reachable = 0;
    e.public_ip_reachable = 0;
    e.https_reachable = 0;
    evaluate("local peer works while other sites fail",
             &e, NET_PRIMARY_INTRANET_CORE, NET_SCOPE_MULTIPLE_SEGMENTS,
             NET_FINDING_INTRANET_OUTAGE);

    e = healthy();
    e.other_sites_configured = 1;
    e.other_sites_reachable = 1;
    e.other_site_tested[0] = 1;
    e.other_site_reachable[0] = 1;
    e.other_site_tested[1] = 1;
    e.other_site_reachable[1] = 0;
    evaluate("one failed other-site reference is not hidden by one working site",
             &e, NET_PRIMARY_INTRANET_PARTIAL, NET_SCOPE_INTRANET_REFERENCE,
             NET_FINDING_INTRANET_PARTIAL);

    e = healthy();
    e.other_sites_configured = 1;
    e.other_sites_reachable = 0;
    e.other_site_tested[0] = 1;
    e.other_site_reachable[0] = 0;
    evaluate("public HTTPS does not hide a failed internal reference",
             &e, NET_PRIMARY_INTRANET_CORE, NET_SCOPE_MULTIPLE_SEGMENTS,
             NET_FINDING_INTRANET_OUTAGE);

    e = healthy();
    e.public_ip_reachable = 1;
    e.https_reachable = 0;
    e.proxy_enabled = 1;
    evaluate("public IP works while HTTPS fails and proxy is configured",
             &e, NET_PRIMARY_PROXY_OR_HTTPS, NET_SCOPE_UNKNOWN,
             NET_FINDING_HTTPS_FAIL | NET_FINDING_PROXY);

    e = healthy();
    e.dns_tested = 0;
    e.dns_resolution_ok = 0;
    evaluate("untested DNS is not a DNS failure",
             &e, NET_PRIMARY_ONLINE, NET_SCOPE_UNKNOWN, 0);

    e = healthy();
    e.public_ip_configured = 0;
    e.public_ip_reachable = 0;
    e.dns_configured = 0;
    e.dns_tested = 0;
    e.dns_resolution_ok = 0;
    e.public_ip_reachable = 0;
    e.https_configured = 0;
    e.https_reachable = 0;
    evaluate("no public probes cannot prove outage", &e,
             NET_PRIMARY_INTRANET_OK_PUBLIC_UNKNOWN,
             NET_SCOPE_UNKNOWN, 0);

    if (failures) {
        fprintf(stderr, "%d network policy test(s) failed\n", failures);
        return 1;
    }
    puts("All network policy tests passed.");
    return 0;
}
