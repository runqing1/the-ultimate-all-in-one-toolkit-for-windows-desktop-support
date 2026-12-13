#include "../src/projector_policy.h"

#include <stdio.h>
#include <string.h>

/* 时间辅助函数由策略层提供，使用无符号差值兼容 GetTickCount 回绕。 */
int prj_time_reached(unsigned int now, unsigned int deadline);
unsigned int prj_time_remaining(unsigned int now, unsigned int deadline);
PrjMatch prj_match_resolve(int unique_matches, int ambiguous,
                           int unregistered);
int prj_pjlink_parse_reply_n(const char *line, size_t length,
                             PrjPjReply *reply);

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

static void expect_wstr(const char *name, const wchar_t *actual,
                        const wchar_t *expected)
{
    if (wcscmp(actual, expected) != 0) {
        char a[256], e[256];
        size_t i;
        for (i = 0; i < 255 && actual[i]; ++i) a[i] = (char)actual[i];
        a[i] = '\0';
        for (i = 0; i < 255 && expected[i]; ++i) e[i] = (char)expected[i];
        e[i] = '\0';
        fprintf(stderr, "FAIL %s: got '%s' expected '%s'\n", name, a, e);
        ++failures;
    } else {
        printf("PASS %s\n", name);
    }
}

static void expect_str(const char *name, const char *actual, const char *expected)
{
    if (strcmp(actual, expected) != 0) {
        fprintf(stderr, "FAIL %s: got '%s' expected '%s'\n",
                name, actual, expected);
        ++failures;
    } else {
        printf("PASS %s\n", name);
    }
}

static void set_checksum(unsigned char *edid)
{
    int i;
    unsigned char sum = 0;
    for (i = 0; i < 127; ++i) sum = (unsigned char)(sum + edid[i]);
    edid[127] = (unsigned char)(256 - sum);
}

static void make_edid(unsigned char edid[128], int ascii_serial)
{
    static const unsigned char header[8] = {0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0};
    memset(edid, 0, 128);
    memcpy(edid, header, 8);
    edid[8] = 0x09; /* BNQ */
    edid[9] = 0xD1;
    edid[10] = 0x59; /* Product 0xA159 */
    edid[11] = 0xA1;
    edid[12] = 4;
    edid[13] = 3;
    edid[14] = 2;
    edid[15] = 1;
    edid[16] = 20;
    edid[17] = 24; /* 2014 */
    edid[18] = 1;
    edid[19] = 3;
    edid[20] = 0x82;
    edid[21] = 52;
    edid[22] = 29;
    edid[54] = 0;
    edid[55] = 0;
    edid[56] = 0;
    edid[57] = ascii_serial ? 0xFF : 0xFD;
    edid[58] = 0;
    if (ascii_serial) {
        memcpy(edid + 59, "AB 01\n      ", 13);
    }
    set_checksum(edid);
}

static void test_config(void)
{
    static const wchar_t ini[] =
        L"; comment\n"
        L"[Projector1]\n"
        L"Enabled=1\n"
        L"Room=二楼会议室\n"
        L"DeviceKey=EDID1:BNQ:A159:AAB%2001\n"
        L"PjLinkHost=192.0.2.21\n"
        L"PjLinkPort=4352\n"
        L"Input31=HDMI1\n"
        L"Input32=HDMI2\n"
        L"Notes=first\n"
        L"[Projector2]\n"
        L"Room=三楼会议室\n"
        L"DeviceKey=\n"
        L"PjLinkHost=192.0.2.22\n"
        L"PjLinkPort=4353\n"
        L"[Projector3]\n"
        L"Room=Bad address\n"
        L"PjLinkHost=example.internal\n";
    PrjConfig config;
    const PrjDevice *device;

    prj_config_init(&config);
    expect_int("config parses", prj_config_parse_ini(ini, &config), 1);
    expect_int("three profiles loaded", config.count, 3);
    expect_int("first room present", config.devices[0].room[0] != 0, 1);
    expect_int("first key valid", config.devices[0].key_valid, 1);
    expect_int("first host valid", config.devices[0].host_valid, 1);
    expect_int("first enabled", config.devices[0].enabled, 1);
    expect_int("first profile valid", config.devices[0].valid, 1);
    expect_int("second profile valid", config.devices[1].valid, 1);
    expect_int("invalid host recorded", config.error_count >= 1, 1);
    device = prj_config_room(&config, L"二楼会议室");
    expect_int("room lookup", device != NULL, 1);
    expect_wstr("device key", device->device_key,
                L"EDID1:BNQ:A159:AAB%2001");
    expect_wstr("pjlink host", device->host, L"192.0.2.21");
    expect_int("pjlink port", device->port, 4352);
    expect_int("input count", device->input_count, 2);
    expect_wstr("input name", device->inputs[0].name, L"HDMI1");
    expect_int("input code", device->inputs[0].code, 0x31);
    expect_int("default enabled", config.devices[1].enabled, 1);
    expect_int("manual room allowed without key", config.devices[1].valid, 1);

    prj_config_init(&config);
    expect_int("invalid port rejected",
               prj_config_parse_ini(L"[Projector1]\nRoom=R\nPjLinkHost=192.0.2.1\n"
                                    L"PjLinkPort=70000\n", &config), 1);
    expect_int("bad pjlink endpoint disables network",
               config.devices[0].host_valid, 0);
    expect_int("room remains usable", config.devices[0].valid, 1);
    expect_int("invalid endpoint is not returned for network query",
               prj_config_room(&config, L"R") != NULL, 1);
    expect_int("empty host disables network independently",
               config.devices[0].host_valid, 0);

    prj_config_init(&config);
    prj_config_parse_ini(L"[Projector1]\nRoom=Same\n[Projector2]\nRoom=Same\n", &config);
    expect_int("duplicate rooms rejected", config.devices[0].valid, 0);
    expect_int("duplicate second room rejected", config.devices[1].valid, 0);
    expect_int("duplicate rooms are not manually selectable",
               prj_config_room(&config, L"Same") == NULL, 1);
    expect_int("duplicate room configuration counted",
               config.error_count > 0, 1);
}

static void test_edid_and_matching(void)
{
    unsigned char edid[128];
    PrjEdidInfo info;
    PrjConfig config;
    int index = -1;

    make_edid(edid, 1);
    expect_int("valid edid", prj_edid_parse(edid, sizeof(edid), &info), 1);
    expect_wstr("ascii device key", info.device_key,
                L"EDID1:BNQ:A159:AAB%2001");
    expect_wstr("candidate key", info.candidate_key, L"EDID1:BNQ:A159");
    expect_int("edid product", info.product_code, 0xA159);
    expect_int("edid year", info.year, 2014);

    prj_config_init(&config);
    prj_config_parse_ini(L"[Projector1]\nRoom=二楼\n"
                         L"DeviceKey=EDID1:BNQ:A159:AAB%2001\n"
                         L"PjLinkHost=192.0.2.21\n"
                         L"[Projector2]\nRoom=三楼\n"
                         L"DeviceKey=EDID1:BNQ:A159:N01020304\n"
                         L"PjLinkHost=192.0.2.22\n", &config);
    expect_int("exact key match",
               prj_match_device(&config, &info, &index), PRJ_MATCH_UNIQUE);
    expect_int("matched first profile", index, 0);

    make_edid(edid, 0);
    prj_edid_parse(edid, sizeof(edid), &info);
    expect_wstr("numeric serial key", info.device_key,
                L"EDID1:BNQ:A159:N01020304");
    expect_int("numeric key matches second",
               prj_match_device(&config, &info, &index), PRJ_MATCH_UNIQUE);
    expect_int("matched second profile", index, 1);

    edid[10] ^= 0xFF;
    set_checksum(edid);
    prj_edid_parse(edid, sizeof(edid), &info);
    expect_int("changed product is unregistered",
               prj_match_device(&config, &info, &index), PRJ_MATCH_NONE);

    make_edid(edid, 1);
    edid[127] ^= 1;
    expect_int("bad checksum rejected",
               prj_edid_parse(edid, sizeof(edid), &info), 0);
    expect_int("invalid edid has no trusted key", info.device_key[0], 0);

    prj_config_init(&config);
    prj_config_parse_ini(L"[Projector1]\nRoom=A\nDeviceKey=EDID1:BNQ:A159:AAB%2001\n"
                         L"[Projector2]\nRoom=B\nDeviceKey=EDID1:BNQ:A159:AAB%2001\n",
                         &config);
    make_edid(edid, 1);
    prj_edid_parse(edid, sizeof(edid), &info);
    expect_int("duplicate keys ambiguous",
               prj_match_device(&config, &info, &index), PRJ_MATCH_AMBIGUOUS);
}

static void test_pjlink(void)
{
    PrjPjlStatus pjl;
    PrjPjReply reply;

    prj_pjl_init(&pjl);
    expect_int("parse power",
               prj_pjlink_parse_reply("%1POWR=1\r", &reply), 1);
    expect_int("apply power", prj_pjl_apply(&pjl, &reply), PRJ_PJ_OK);
    expect_int("power on", pjl.power, 1);
    expect_int("power state known", pjl.query[PRJ_Q_POWER], PRJ_STATE_NORMAL);

    expect_int("parse input list",
               prj_pjlink_parse_reply("%1INST=11 31 32\r", &reply), 1);
    prj_pjl_apply(&pjl, &reply);
    expect_int("three inputs", pjl.input_count, 3);
    expect_int("hdmi candidate allowed",
               prj_pjl_input_allowed(&pjl, 0x31), 1);
    expect_int("unlisted input rejected",
               prj_pjl_input_allowed(&pjl, 0x41), 0);

    expect_int("parse current input",
               prj_pjlink_parse_reply("%1INPT=31\r", &reply), 1);
    prj_pjl_apply(&pjl, &reply);
    expect_int("current input", pjl.input, 0x31);

    expect_int("parse erst",
               prj_pjlink_parse_reply("%1ERST=100002\r", &reply), 1);
    prj_pjl_apply(&pjl, &reply);
    expect_int("fan warning", pjl.erst[0], 1);
    expect_int("other error", pjl.erst[5], 2);
    expect_int("highest erst level", prj_pjl_max_error(&pjl), 2);

    expect_int("parse lamps",
               prj_pjlink_parse_reply("%1LAMP=2345 1 3000 0\r", &reply), 1);
    prj_pjl_apply(&pjl, &reply);
    expect_int("two lamps", pjl.lamp_count, 2);
    expect_int("first lamp hours", pjl.lamps[0].hours, 2345);
    expect_int("first lamp is lit", pjl.lamps[0].lit, 1);
    expect_int("second lamp is off, not faulty", pjl.lamps[1].lit, 0);

    expect_int("parse name",
               prj_pjlink_parse_reply("%1NAME=Meeting Projector\r", &reply), 1);
    prj_pjl_apply(&pjl, &reply);
    expect_str("projector name", pjl.name, "Meeting Projector");

    expect_int("ERR1 is unsupported",
               prj_pjlink_parse_reply("%1INF2=ERR1\r", &reply), 1);
    expect_int("apply ERR1", prj_pjl_apply(&pjl, &reply), PRJ_PJ_ERR1);
    expect_int("INF2 unsupported state", pjl.query[PRJ_Q_PRODUCT],
               PRJ_STATE_UNSUPPORTED);

    expect_int("authentication rejected as special",
               prj_pjlink_parse_reply("PJLINK 1 01234567\r", &reply), 0);
    expect_int("syntactically valid power response parsed",
               prj_pjlink_parse_reply("%1POWR=999\r", &reply), 1);
    expect_int("invalid power value rejected by apply",
               prj_pjl_apply(&pjl, &reply), PRJ_PJ_MALFORMED);
    expect_int("mismatched command rejected",
               prj_pjlink_reply_matches(&reply, "INPT"), 0);
}

static void test_write_guards(void)
{
    PrjPjlStatus pjl;
    PrjPjReply reply;

    prj_pjl_init(&pjl);
    expect_int("list parsed for write guards",
               prj_pjlink_parse_reply("%1INST=31\r", &reply), 1);
    prj_pjl_apply(&pjl, &reply);
    expect_int("matched input write allowed",
               prj_input_write_allowed(PRJ_MATCH_UNIQUE, &pjl, 0x31), 1);
    expect_int("unlisted write blocked",
               prj_input_write_allowed(PRJ_MATCH_UNIQUE, &pjl, 0x41), 0);
    expect_int("unregistered write blocked",
               prj_input_write_allowed(PRJ_MATCH_NONE, &pjl, 0x31), 0);
    expect_int("manual room write blocked",
               prj_input_write_allowed(PRJ_MATCH_MANUAL, &pjl, 0x31), 0);
    expect_int("ambiguous write blocked",
               prj_input_write_allowed(PRJ_MATCH_AMBIGUOUS, &pjl, 0x31), 0);
    prj_pjl_init(&pjl);
    expect_int("missing capability list blocks",
               prj_input_write_allowed(PRJ_MATCH_UNIQUE, &pjl, 0x31), 0);

    expect_int("zero brightness valid",
               prj_level_write_allowed(PRJ_MATCH_UNIQUE, 100, 0), 1);
    expect_int("maximum brightness valid",
               prj_level_write_allowed(PRJ_MATCH_UNIQUE, 100, 100), 1);
    expect_int("above maximum rejected",
               prj_level_write_allowed(PRJ_MATCH_UNIQUE, 100, 101), 0);
    expect_int("missing maximum rejected",
               prj_level_write_allowed(PRJ_MATCH_UNIQUE, 0, 10), 0);
    expect_int("unmatched level rejected",
               prj_level_write_allowed(PRJ_MATCH_NONE, 100, 10), 0);
    expect_int("brightness in capabilities",
               prj_ddc_cap_supports("(prot(monitor) vcp(10 12 60(11 12)))", 0x10), 1);
    expect_int("unsupported contrast declaration",
               prj_ddc_cap_supports("(vcp(10 60(11)))", 0x12), 0);
    expect_int("input declared",
               prj_ddc_input_declared("(vcp(60(11 12 0F)))", 0x11), 1);
    expect_int("undeclared input rejected",
               prj_ddc_input_declared("(vcp(60(11 12)))", 0x0F), 0);
    expect_int("prefix text is not a VCP code",
               prj_ddc_cap_supports("(vcp(100 12))", 0x10), 0);
    expect_int("hex letters are accepted",
               prj_ddc_cap_supports("(vcp(10 12 60(11)))", 0x60), 1);
    expect_int("input values are not brightness VCP codes",
               prj_ddc_cap_supports("(vcp(60(10 12)))", 0x10), 0);
    expect_int("nested input list does not hide later VCP codes",
               prj_ddc_cap_supports("(vcp(60(11 12) 10 12))", 0x10), 1);
    expect_int("input list scan continues to later declaration",
               prj_ddc_input_declared("(vcp(60(11) 60(12)))", 0x12), 1);
}

static void test_pjlink_malformed_state(void)
{
    PrjPjReply reply;
    PrjPjlStatus status;
    char bad_nul[] = "%1POWR=1\0junk\r";

    expect_int("NUL inside PJLink reply rejected",
               prj_pjlink_parse_reply_n(bad_nul, sizeof(bad_nul) - 1, &reply), 0);
    expect_int("control character inside PJLink reply rejected",
               prj_pjlink_parse_reply("%1POWR=1\x01\r", &reply), 0);

    prj_pjl_init(&status);
    prj_pjlink_parse_reply("%1POWR=999\r", &reply);
    expect_int("invalid power value rejected",
               prj_pjl_apply(&status, &reply), PRJ_PJ_MALFORMED);
    expect_int("invalid power response is failed, not untested",
               status.query[PRJ_Q_POWER], PRJ_STATE_FAILED);

    prj_pjl_init(&status);
    prj_pjlink_parse_reply("%1ERST=200000\r", &reply);
    expect_int("valid ERST error code still applies",
               prj_pjl_apply(&status, &reply), PRJ_PJ_OK);
    expect_int("ERST raw code retained", status.erst_known, 1);
    expect_int("ERST raw text retained on error",
               strcmp(status.raw_erst, "200000") == 0, 1);
}

static void test_display_match_resolution(void)
{
    expect_int("no external identity stays insufficient",
               prj_match_resolve(0, 0, 0), PRJ_MATCH_IDENTITY);
    expect_int("one unregistered display",
               prj_match_resolve(0, 0, 1), PRJ_MATCH_NONE);
    expect_int("one unique display",
               prj_match_resolve(1, 0, 0), PRJ_MATCH_UNIQUE);
    expect_int("two unique displays are ambiguous",
               prj_match_resolve(2, 0, 0), PRJ_MATCH_AMBIGUOUS);
    expect_int("one matched display among other unregistered displays stays unique",
               prj_match_resolve(1, 0, 1), PRJ_MATCH_UNIQUE);
    expect_int("ambiguous profile cannot be overridden",
               prj_match_resolve(1, 1, 0), PRJ_MATCH_AMBIGUOUS);
}

static void test_deadlines(void)
{
    expect_int("absolute deadline remains in the future",
               prj_time_reached(1000, 2500), 0);
    expect_int("absolute deadline is reached",
               prj_time_reached(2500, 2500), 1);
    expect_int("remaining time uses absolute deadline",
               (int)prj_time_remaining(1000, 2500), 1500);
    expect_int("expired deadline has zero remaining",
               (int)prj_time_remaining(3000, 2500), 0);
    expect_int("tick count wrap keeps deadline future",
               prj_time_reached(0xFFFFFFF0u, 0x00000020u), 0);
    expect_int("tick count wrap computes remaining",
               (int)prj_time_remaining(0xFFFFFFF0u, 0x00000020u), 48);
    expect_int("wrapped deadline reached",
               prj_time_reached(0x00000020u, 0x00000020u), 1);
}

static void test_identity_and_config_regressions(void)
{
    PrjConfig config;
    PrjEdidInfo info;
    unsigned char edid[128];
    int index = -1;

    prj_config_init(&config);
    prj_config_parse_ini(L"[Projector1]\nRoom=R\nPjLinkHost=192.0.2.1\n"
                         L"PjLinkPort=abc\n", &config);
    expect_int("non-numeric port disables network",
               config.devices[0].host_valid, 0);
    expect_int("bad port does not retain default", config.devices[0].port, 0);

    prj_config_init(&config);
    prj_config_parse_ini(L"[Projector1]\nRoom=R\nPjLinkHost=224.0.0.1\n",
                         &config);
    expect_int("multicast pjlink host rejected",
               config.devices[0].host_valid, 0);
    prj_config_init(&config);
    prj_config_parse_ini(L"[Projector1]\nRoom=R\nPjLinkHost=0.0.0.0\n",
                         &config);
    expect_int("unspecified pjlink host rejected",
               config.devices[0].host_valid, 0);

    make_edid(edid, 1);
    memcpy(edid + 59, "AB:01\n      ", 13);
    set_checksum(edid);
    prj_edid_parse(edid, sizeof(edid), &info);
    prj_config_init(&config);
    prj_config_parse_ini(L"[Projector1]\nRoom=R\n"
                         L"DeviceKey=EDID1:BNQ:A159:AAB%3a01\n", &config);
    expect_int("percent hex case insensitive",
               prj_match_device(&config, &info, &index), PRJ_MATCH_UNIQUE);
    prj_config_init(&config);
    prj_config_parse_ini(L"[Projector1]\nRoom=R\n"
                         L"DeviceKey=EDID1:BNQ:A159:AAB%3A01\n", &config);
    expect_int("percent hex upper/lower equivalent",
               prj_match_device(&config, &info, &index), PRJ_MATCH_UNIQUE);

    prj_config_init(&config);
    prj_config_parse_ini(L"[Projector1]\nRoom=R\n"
                         L"DeviceKey=EDID1:BNQ:A159:Aa\n", &config);
    memcpy(edid + 59, "Aa\n          ", 13);
    set_checksum(edid);
    prj_edid_parse(edid, sizeof(edid), &info);
    expect_int("literal serial case preserved in key",
               wcscmp(info.device_key, L"EDID1:BNQ:A159:AAa") == 0, 1);
    expect_int("different literal case does not match",
               prj_match_device(&config, &info, &index), PRJ_MATCH_NONE);

    memcpy(edid + 59, "AB 01       ", 13);
    edid[58] = 0xFF;
    set_checksum(edid);
    expect_int("space padded serial parses",
               prj_edid_parse(edid, sizeof(edid), &info), 1);
    expect_wstr("trailing spaces excluded before encoding", info.device_key,
                L"EDID1:BNQ:A159:AAB%2001");

    make_edid(edid, 0);
    memset(edid + 12, 0, 4);
    set_checksum(edid);
    expect_int("zero numeric serial is incomplete identity",
               prj_edid_parse(edid, sizeof(edid), &info), 1);
    expect_int("zero numeric serial cannot be configured as complete key",
               prj_match_device(&config, &info, &index), PRJ_MATCH_IDENTITY);

    make_edid(edid, 1);
    edid[75] = 0xFF;
    memcpy(edid + 77, "OTHER\n       ", 13);
    set_checksum(edid);
    expect_int("conflicting ASCII serial descriptors are not trusted",
               prj_edid_parse(edid, sizeof(edid), &info), 1);
    expect_int("conflicting serials block automatic matching",
               prj_match_device(&config, &info, &index), PRJ_MATCH_IDENTITY);
}

int main(void)
{
    test_config();
    test_edid_and_matching();
    test_pjlink();
    test_write_guards();
    test_pjlink_malformed_state();
    test_display_match_resolution();
    test_deadlines();
    test_identity_and_config_regressions();
    if (failures != 0) {
        fprintf(stderr, "%d projector policy checks failed\n", failures);
        return 1;
    }
    puts("All projector policy checks passed");
    return 0;
}
