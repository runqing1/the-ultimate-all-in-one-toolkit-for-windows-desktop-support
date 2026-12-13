#include "../src/device_policy.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void expect_int(const char *name, unsigned int actual, unsigned int expected)
{
    if (actual != expected) {
        fprintf(stderr, "FAIL %s: got 0x%X expected 0x%X\n",
                name, actual, expected);
        ++failures;
    } else {
        printf("PASS %s\n", name);
    }
}

static void expect_host(const char *name, const wchar_t *printer,
                        const wchar_t *server, int expected_result,
                        const wchar_t *expected_host)
{
    wchar_t host[64] = {0};
    int result = device_policy_shared_host(printer, server, host, 64);
    if (result != expected_result ||
        (result && wcscmp(host, expected_host) != 0)) {
        wprintf(L"FAIL %s: result=%d host=%s expected_result=%d expected=%s\n",
                name, result, host, expected_result, expected_host);
        ++failures;
    } else {
        printf("PASS %s\n", name);
    }
}

static DeviceSignals no_signals(void)
{
    DeviceSignals signals;
    memset(&signals, 0, sizeof(signals));
    return signals;
}

int main(void)
{
    DeviceSignals signals = no_signals();

    expect_int("healthy device has no hints",
               device_policy_classify(&signals), DEVICE_HINT_NONE);

    signals = no_signals();
    signals.paper_jam = 1;
    expect_int("explicit jam is identified",
               device_policy_classify(&signals), DEVICE_HINT_JAM);

    signals = no_signals();
    signals.user_intervention = 1;
    expect_int("generic intervention is not called a jam",
               device_policy_classify(&signals), DEVICE_HINT_INTERVENTION);

    signals = no_signals();
    signals.error = 1;
    expect_int("generic error stays unknown",
               device_policy_classify(&signals), DEVICE_HINT_UNKNOWN_ERROR);

    signals = no_signals();
    signals.paper_out = 1;
    signals.paper_problem = 1;
    expect_int("paper status combined without duplication",
               device_policy_classify(&signals), DEVICE_HINT_PAPER);

    signals = no_signals();
    signals.door_open = 1;
    signals.output_bin_full = 1;
    signals.toner_low = 1;
    signals.no_toner = 1;
    expect_int("door output and consumable hints",
               device_policy_classify(&signals),
               DEVICE_HINT_DOOR | DEVICE_HINT_OUTPUT_FULL | DEVICE_HINT_TONER);

    signals = no_signals();
    signals.offline = 1;
    signals.work_offline = 1;
    expect_int("offline flags produce one hint",
               device_policy_classify(&signals), DEVICE_HINT_OFFLINE);

    signals = no_signals();
    signals.paused = 1;
    expect_int("paused queue identified",
               device_policy_classify(&signals), DEVICE_HINT_PAUSED);

    signals = no_signals();
    signals.server_unknown = 1;
    expect_int("unknown server/device state is not called offline",
               device_policy_classify(&signals), DEVICE_HINT_SERVER);

    signals = no_signals();
    signals.server_offline = 1;
    expect_int("server offline uses offline hint",
               device_policy_classify(&signals), DEVICE_HINT_OFFLINE);

    signals = no_signals();
    signals.not_available = 1;
    signals.power_save = 1;
    expect_int("unavailable and power save are distinct",
               device_policy_classify(&signals),
               DEVICE_HINT_UNAVAILABLE | DEVICE_HINT_POWER_SAVE);

    expect_int("USB port", device_policy_port_kind(L"USB001"), DEVICE_PORT_USB);
    expect_int("USB port lowercase", device_policy_port_kind(L"usbprint"),
               DEVICE_PORT_USB);
    expect_int("shared UNC port", device_policy_port_kind(L"\\\\HOST\\Printer"),
               DEVICE_PORT_SHARED);
    expect_int("TCP IP port", device_policy_port_kind(L"IP_192.168.1.20"),
               DEVICE_PORT_NETWORK);
    expect_int("WSD port", device_policy_port_kind(L"WSD-abc"),
               DEVICE_PORT_NETWORK);
    expect_int("standard TCP IP monitor port",
               device_policy_port_kind(L"TCP/IP_Printer"), DEVICE_PORT_NETWORK);
    expect_int("LPT is local", device_policy_port_kind(L"LPT1:"),
               DEVICE_PORT_LOCAL);
    expect_int("COM is local", device_policy_port_kind(L"COM3:"),
               DEVICE_PORT_LOCAL);
    expect_int("FILE port is unknown rather than physical USB",
               device_policy_port_kind(L"FILE:"), DEVICE_PORT_UNKNOWN);
    expect_int("NULL port is unknown", device_policy_port_kind(L"NUL:"),
               DEVICE_PORT_UNKNOWN);
    expect_int("NULL name is unknown", device_policy_port_kind(NULL),
               DEVICE_PORT_UNKNOWN);

    expect_host("UNC printer name", L"\\\\FRONTPC\\MFP", NULL, 1, L"FRONTPC");
    expect_host("IP address host", L"\\\\192.168.1.50\\MFP", NULL, 1,
                L"192.168.1.50");
    expect_host("server field fallback", L"LocalPrinter", L"\\\\SRV01", 1,
                L"SRV01");
    expect_host("printer name takes precedence", L"\\\\PC01\\P", L"\\\\SRV02", 1,
                L"PC01");
    expect_host("local printer has no host", L"MFP", NULL, 0, L"");
    expect_host("single leading slash rejected", L"\\PC01\\P", NULL, 0, L"");
    expect_host("missing share still yields host", L"\\\\PC01", NULL, 1, L"PC01");
    expect_host("empty host rejected", L"\\\\\\P", NULL, 0, L"");
    expect_host("path traversal rejected", L"\\\\..\\P", NULL, 0, L"");
    expect_host("slash inside host rejected", L"\\\\PC/01\\P", NULL, 0, L"");
    expect_host("ordinary host fits output buffer", L"\\\\LONGHOST\\P", NULL, 1,
                L"LONGHOST");
    {
        wchar_t tiny[4] = {0};
        if (device_policy_shared_host(L"\\\\LONGHOST\\P", NULL, tiny, 4) != 0) {
            puts("FAIL small output buffer rejected");
            ++failures;
        } else {
            puts("PASS small output buffer rejected");
        }
    }

    if (failures) {
        fprintf(stderr, "%d device policy test(s) failed\n", failures);
        return 1;
    }
    puts("All device policy tests passed.");
    return 0;
}
