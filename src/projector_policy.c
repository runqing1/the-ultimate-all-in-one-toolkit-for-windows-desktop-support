#include "projector_policy.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>

static wchar_t *trim(wchar_t *text)
{
    wchar_t *end;
    while (*text == L' ' || *text == L'\t' || *text == L'\r') ++text;
    end = text + wcslen(text);
    while (end > text &&
           (end[-1] == L' ' || end[-1] == L'\t' || end[-1] == L'\r')) {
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
        if (towlower(*key++) != towlower(*expected++)) return 0;
    }
    return *key == L'\0' && *expected == L'\0';
}

static int ascii_prefix_icase(const wchar_t *a, const wchar_t *b, size_t count)
{
    size_t i;
    for (i = 0; i < count; ++i) {
        if (towlower(a[i]) != towlower(b[i])) return 0;
    }
    return 1;
}

static void copy_text(wchar_t *dst, size_t cch, const wchar_t *src)
{
    if (cch == 0) return;
    if (src == NULL) src = L"";
    wcsncpy(dst, src, cch - 1);
    dst[cch - 1] = L'\0';
}

static int parse_hex2(const wchar_t *text, int *value)
{
    int i;
    int result = 0;
    if (wcslen(text) != 2) return 0;
    for (i = 0; i < 2; ++i) {
        wchar_t c = text[i];
        int digit;
        if (c >= L'0' && c <= L'9') digit = c - L'0';
        else if (c >= L'a' && c <= L'f') digit = c - L'a' + 10;
        else if (c >= L'A' && c <= L'F') digit = c - L'A' + 10;
        else return 0;
        result = result * 16 + digit;
    }
    *value = result;
    return 1;
}

static int ascii_narrow(const wchar_t *wide, char *out, size_t cch)
{
    size_t i;
    if (wide == NULL || out == NULL || cch == 0) return 0;
    for (i = 0; wide[i] != L'\0'; ++i) {
        if (i + 1 >= cch || wide[i] > 127) return 0;
        out[i] = (char)wide[i];
    }
    out[i] = '\0';
    return 1;
}

static int valid_ipv4(const wchar_t *text)
{
    int parts = 0;
    int value = 0;
    int digits = 0;
    int first = 0;
    if (text == NULL || *text == L'\0') return 0;
    for (;;) {
        wchar_t c = *text++;
        if (c >= L'0' && c <= L'9') {
            if (++digits > 3) return 0;
            value = value * 10 + (c - L'0');
            if (value > 255) return 0;
        } else if (c == L'.' || c == L'\0') {
            if (digits == 0 || ++parts > 4) return 0;
            if (parts == 1) first = value;
            if (parts == 4 && value == 0) return 0;
            value = 0;
            digits = 0;
            if (c == L'\0') break;
        } else {
            return 0;
        }
    }
    return parts == 4 && first != 0 && first < 224;
}

/* 校验 DeviceKey 的版本、字段数和百分号编码，避免把残缺身份用于控制。 */
static int hex_digit_wide(wchar_t c)
{
    return (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f') ||
           (c >= L'A' && c <= L'F');
}

static int valid_device_key(const wchar_t *key)
{
    const wchar_t *p = key;
    int fields = 2; /* EDID1 已跳过，当前处于第二个字段 */
    int serial_prefix = 0;
    if (wcsncmp(p, L"EDID1:", 6) != 0) return 0;
    p += 6;
    while (*p) {
        if (*p == L':') {
            ++fields;
            if (fields > 4) return 0;
        } else if (*p == L'%') {
            int i;
            for (i = 1; i <= 2; ++i) {
                wchar_t c = p[i];
                if (!hex_digit_wide(c)) return 0;
            }
            p += 2;
        }
        ++p;
    }
    if (fields != 4) return 0;
    p = wcsrchr(key, L':');
    if (p == NULL || (p[1] != L'A' && p[1] != L'N')) return 0;
    serial_prefix = p[1];
    if (serial_prefix == L'N') {
        int i;
        if (wcslen(p + 2) != 8) return 0;
        for (i = 0; i < 8; ++i) {
            wchar_t c = p[i + 2];
            if (!((c >= L'0' && c <= L'9') ||
                  (c >= L'a' && c <= L'f') ||
                  (c >= L'A' && c <= L'F'))) return 0;
        }
    } else if (p[2] == L'\0') {
        return 0;
    }
    return 1;
}

void prj_config_init(PrjConfig *config)
{
    int i;
    if (config == NULL) return;
    memset(config, 0, sizeof(*config));
    for (i = 0; i < PRJ_MAX_DEVICES; ++i) {
        config->devices[i].enabled = 1;
        config->devices[i].port = 4352;
    }
}

const PrjDevice *prj_config_room(const PrjConfig *config, const wchar_t *room)
{
    int i;
    if (config == NULL || room == NULL) return NULL;
    for (i = 0; i < config->count; ++i) {
        if (config->devices[i].valid &&
            key_equals(config->devices[i].room, room)) {
            return &config->devices[i];
        }
    }
    return NULL;
}

int prj_config_parse_ini(const wchar_t *text, PrjConfig *config)
{
    const wchar_t *cursor;
    PrjDevice *current = NULL;

    if (text == NULL || config == NULL) return 0;
    cursor = text;
    while (*cursor) {
        const wchar_t *line_end = wcschr(cursor, L'\n');
        size_t length = line_end ? (size_t)(line_end - cursor) : wcslen(cursor);
        wchar_t line[1024];
        wchar_t *clean;
        wchar_t *equals;

        if (length > 1023) length = 1023;
        wcsncpy(line, cursor, length);
        line[length] = L'\0';
        clean = trim(line);
        if (*clean == L'\0' || *clean == L';' || *clean == L'#') goto next;

        if (*clean == L'[') {
            wchar_t *close = wcschr(clean, L']');
            wchar_t section[64];
            size_t section_len;
            if (close == NULL) {
                current = NULL;
                goto next;
            }
            *close = L'\0';
            copy_text(section, sizeof(section) / sizeof(section[0]), clean + 1);
            section_len = wcslen(section);
            if (section_len >= 9 && ascii_prefix_icase(section, L"Projector", 9)) {
                if (config->count < PRJ_MAX_DEVICES) {
                    current = &config->devices[config->count++];
                    current->enabled = 1;
                    current->port = 4352;
                    current->valid = 1;
                    current->key_valid = 1;
                    current->host_valid = 1;
                } else {
                    current = NULL;
                    ++config->error_count;
                }
            } else {
                current = NULL;
                ++config->ignored_sections;
            }
            goto next;
        }

        equals = wcschr(clean, L'=');
        if (equals == NULL || current == NULL) goto next;
        *equals = L'\0';
        {
            wchar_t *key = trim(clean);
            wchar_t *value = trim(equals + 1);
            if (key_equals(key, L"Enabled")) {
                if (wcscmp(value, L"0") == 0) current->enabled = 0;
                else if (wcscmp(value, L"1") == 0) current->enabled = 1;
                else {
                    current->valid = 0;
                    ++config->error_count;
                }
            } else if (key_equals(key, L"Room")) {
                copy_text(current->room, PRJ_ROOM_CCH, value);
            } else if (key_equals(key, L"DeviceKey")) {
                copy_text(current->device_key, PRJ_KEY_CCH, value);
                current->key_valid = value[0] == L'\0' || valid_device_key(value);
                if (!current->key_valid) ++config->error_count;
            } else if (key_equals(key, L"PjLinkHost")) {
                copy_text(current->host, PRJ_HOST_CCH, value);
                current->host_valid = value[0] == L'\0' || valid_ipv4(value);
                if (!current->host_valid) ++config->error_count;
            } else if (key_equals(key, L"PjLinkPort")) {
                char narrow[16];
                char *end = NULL;
                long port;
                if (ascii_narrow(value, narrow, sizeof(narrow)) &&
                    narrow[0] != '\0') {
                    port = strtol(narrow, &end, 10);
                    if (end != NULL && *end == '\0' && port >= 1 && port <= 65535)
                        current->port = (int)port;
                    else {
                        current->port = 0;
                        current->host_valid = 0;
                        ++config->error_count;
                    }
                } else {
                    current->port = 0;
                    current->host_valid = 0;
                    ++config->error_count;
                }
            } else if (key_equals(key, L"Notes")) {
                copy_text(current->notes, PRJ_TEXT_CCH, value);
            } else if ((key[0] == L'I' || key[0] == L'i') &&
                       (key[1] == L'n' || key[1] == L'N') &&
                       (key[2] == L'p' || key[2] == L'P') &&
                       (key[3] == L'u' || key[3] == L'U') &&
                       (key[4] == L't' || key[4] == L'T')) {
                int code;
                if (parse_hex2(key + 5, &code) && current->input_count < PRJ_MAX_INPUTS) {
                    PrjInputName *input = &current->inputs[current->input_count++];
                    input->code = code;
                    copy_text(input->name, PRJ_TEXT_CCH, value);
                }
            }
        }

next:
        if (line_end == NULL) break;
        cursor = line_end + 1;
    }

    {
        int i, j;
        config->loaded_count = config->count;
        for (i = 0; i < config->count; ++i) {
            PrjDevice *a = &config->devices[i];
            if (!a->enabled || a->room[0] == L'\0') a->valid = 0;
            if (!a->key_valid) a->valid = 0;
            /* 地址错误只禁用网络；房间仍可用于通用检测和手动只读入口。 */
            for (j = i + 1; j < config->count; ++j) {
                PrjDevice *b = &config->devices[j];
                if (a->enabled && b->enabled && a->room[0] &&
                    b->room[0] && key_equals(a->room, b->room)) {
                    a->valid = 0;
                    b->valid = 0;
                    ++config->error_count;
                }
            }
        }
        for (i = 0; i < config->count; ++i) {
            if (config->devices[i].valid) ++config->valid_room_count;
        }
    }
    return 1;
}

static int edid_checksum_ok(const unsigned char *edid)
{
    int i;
    unsigned char sum = 0;
    for (i = 0; i < 128; ++i) sum = (unsigned char)(sum + edid[i]);
    return sum == 0;
}

static int pnp_letter(int value)
{
    if (value < 1 || value > 26) return 0;
    return L'A' + value - 1;
}

static int encode_serial(const char *source, char *out, size_t cch)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t used = 0;
    const char *end = source + strlen(source);
    while (end > source && (end[-1] == ' ' || end[-1] == '\t')) --end;
    while (*source == ' ' || *source == '\t') ++source;
    while (source < end) {
        unsigned char c = (unsigned char)*source++;
        if (c < 0x20 || c >= 0x7F || c == '%' || c == ':' || c == '\\' ||
            c == ' ' || c == '\t') {
            if (used + 4 > cch) return 0;
            out[used++] = '%';
            out[used++] = hex[c >> 4];
            out[used++] = hex[c & 15];
        } else {
            if (used + 2 > cch) return 0;
            out[used++] = (char)c;
        }
    }
    while (used > 0 && out[used - 1] == ' ') --used;
    out[used] = '\0';
    return 1;
}

int prj_edid_parse(const unsigned char *edid, size_t length, PrjEdidInfo *info)
{
    int raw_manufacturer;
    int serial_found = 0;
    int serial_conflict = 0;
    char first_serial[40] = {0};
    size_t i;
    unsigned short product;

    if (info == NULL) return 0;
    memset(info, 0, sizeof(*info));
    if (edid == NULL || length < 128 ||
        edid[0] != 0x00 || edid[1] != 0xFF || edid[2] != 0xFF ||
        edid[3] != 0xFF || edid[4] != 0xFF || edid[5] != 0xFF ||
        edid[6] != 0xFF || edid[7] != 0x00 || !edid_checksum_ok(edid)) {
        return 0;
    }

    info->valid = 1;
    raw_manufacturer = (edid[8] << 8) | edid[9];
    info->manufacturer[0] = (wchar_t)pnp_letter((raw_manufacturer >> 10) & 31);
    info->manufacturer[1] = (wchar_t)pnp_letter((raw_manufacturer >> 5) & 31);
    info->manufacturer[2] = (wchar_t)pnp_letter(raw_manufacturer & 31);
    info->manufacturer[3] = L'\0';
    if (info->manufacturer[0] == 0) {
        swprintf(info->manufacturer, 8, L"%04X", raw_manufacturer);
    }
    product = (unsigned short)(edid[10] | (edid[11] << 8));
    info->product_code = product;
    info->numeric_serial = (unsigned int)edid[12] |
                            ((unsigned int)edid[13] << 8) |
                            ((unsigned int)edid[14] << 16) |
                            ((unsigned int)edid[15] << 24);
    info->manufacture_week = edid[16];
    info->year = 1990 + edid[17];
    info->digital_video = (edid[20] & 0x80) != 0;
    info->width_cm = edid[21];
    info->height_cm = edid[22];

    for (i = 54; i + 17 < 126; i += 18) {
        if (edid[i] == 0 && edid[i + 1] == 0 && edid[i + 3] == 0xFF) {
            char serial[14];
            size_t n;
            for (n = 0; n < 13; ++n) {
                unsigned char c = edid[i + 5 + n];
                if (c == 0x0A || c == 0x00) break;
                serial[n] = (c >= 0x20 && c < 0x7F) ? (char)c : ' ';
            }
            serial[n] = '\0';
            if (!encode_serial(serial, info->ascii_serial,
                                sizeof(info->ascii_serial))) {
                info->ascii_serial[0] = '\0';
                return 0;
            }
            if (info->ascii_serial[0] != '\0') {
                if (serial_found &&
                    strcmp(first_serial, info->ascii_serial) != 0)
                    serial_conflict = 1;
                if (!serial_found)
                    memcpy(first_serial, info->ascii_serial,
                           sizeof(first_serial));
                serial_found = 1;
            }
        }
    }

    swprintf(info->candidate_key, PRJ_KEY_CCH, L"EDID1:%ls:%04X",
               info->manufacturer, product);
    if (serial_found) {
        wchar_t encoded[64];
        size_t n;
        for (n = 0; info->ascii_serial[n] != '\0' && n < 63; ++n)
            encoded[n] = (wchar_t)(unsigned char)info->ascii_serial[n];
        encoded[n] = L'\0';
        swprintf(info->device_key, PRJ_KEY_CCH, L"%ls:A%ls",
                   info->candidate_key, encoded);
    } else {
        swprintf(info->device_key, PRJ_KEY_CCH, L"%ls:N%08X",
                   info->candidate_key, info->numeric_serial);
    }
    info->key_complete = info->manufacturer[0] != L'\0' &&
                         !serial_conflict &&
                         (serial_found || info->numeric_serial != 0);
    if (serial_conflict) info->device_key[0] = L'\0';
    return 1;
}

static int key_equivalent(const wchar_t *a, const wchar_t *b)
{
    const wchar_t *serial_a = wcsrchr(a, L':');
    const wchar_t *serial_b = wcsrchr(b, L':');
    size_t prefix_len;
    if (serial_a == NULL || serial_b == NULL) return 0;
    prefix_len = (size_t)(serial_a - a);
    if (prefix_len != (size_t)(serial_b - b)) return 0;
    if (!ascii_prefix_icase(a, b, prefix_len)) return 0;
    if (serial_a[1] == L'A' && serial_b[1] == L'A') {
        const wchar_t *a = serial_a + 2;
        const wchar_t *b = serial_b + 2;
        while (*a && *b) {
            wchar_t ca = *a;
            wchar_t cb = *b;
            if (ca == L'%' && cb == L'%') {
                ca = towlower(a[1]);
                cb = towlower(b[1]);
                if (ca != cb || towlower(a[2]) != towlower(b[2])) return 0;
                a += 3;
                b += 3;
            } else {
                if (ca != cb) return 0;
                ++a;
                ++b;
            }
        }
        return *a == L'\0' && *b == L'\0';
    }
    return key_equals(serial_a + 1, serial_b + 1);
}

PrjMatch prj_match_resolve(int unique_matches, int ambiguous,
                           int unregistered)
{
    if (ambiguous > 0 || unique_matches > 1) return PRJ_MATCH_AMBIGUOUS;
    if (unique_matches == 1) return PRJ_MATCH_UNIQUE;
    if (unregistered > 0) return PRJ_MATCH_NONE;
    return PRJ_MATCH_IDENTITY;
}

int prj_match_device(const PrjConfig *config, const PrjEdidInfo *edid,
                     int *device_index)
{
    int i;
    int matches = 0;
    int found = -1;
    if (device_index != NULL) *device_index = -1;
    if (config == NULL || edid == NULL) return PRJ_MATCH_IDENTITY;
    if (!edid->valid || !edid->key_complete) return PRJ_MATCH_IDENTITY;

    for (i = 0; i < config->count; ++i) {
        const PrjDevice *d = &config->devices[i];
        if (d->valid && d->device_key[0] &&
            key_equivalent(d->device_key, edid->device_key)) {
            ++matches;
            found = i;
        }
    }
    if (matches > 1) return PRJ_MATCH_AMBIGUOUS;
    if (matches == 1) {
        if (device_index != NULL) *device_index = found;
        return PRJ_MATCH_UNIQUE;
    }
    return PRJ_MATCH_NONE;
}

static int ascii_equals(const char *a, const char *b)
{
    while (*a && *b) {
        char ca = *a++;
        char cb = *b++;
        if (ca >= 'a' && ca <= 'z') ca = (char)(ca - 'a' + 'A');
        if (cb >= 'a' && cb <= 'z') cb = (char)(cb - 'a' + 'A');
        if (ca != cb) return 0;
    }
    return *a == '\0' && *b == '\0';
}

static int ascii_number(const char **cursor, unsigned int *value,
                        int min_digits, int max_digits)
{
    const char *p = *cursor;
    unsigned int result = 0;
    int digits = 0;
    while (*p >= '0' && *p <= '9') {
        result = result * 10 + (unsigned int)(*p - '0');
        ++digits;
        ++p;
        if (digits > max_digits) return 0;
    }
    if (digits < min_digits) return 0;
    *cursor = p;
    *value = result;
    return 1;
}

static void copy_ascii(char *dst, size_t cch, const char *src)
{
    size_t n = 0;
    if (cch == 0) return;
    while (src[n] && n + 1 < cch) {
        unsigned char c = (unsigned char)src[n];
        dst[n] = (c >= 0x20 && c < 0x7F) ? (char)c : '?';
        ++n;
    }
    dst[n] = '\0';
}

void prj_pjl_init(PrjPjlStatus *status)
{
    int i;
    if (status == NULL) return;
    memset(status, 0, sizeof(*status));
    for (i = 0; i < PRJ_Q_COUNT; ++i)
        status->query[i] = PRJ_STATE_NOT_TESTED;
}

int prj_pjlink_parse_reply_n(const char *line, size_t length,
                             PrjPjReply *reply)
{
    size_t pos = 0;
    size_t command_len;
    size_t parameter_start;
    size_t parameter_len;

    if (line == NULL || reply == NULL || length < 8) return 0;
    memset(reply, 0, sizeof(*reply));
    if (line[0] != '%' || line[1] != '1') return 0;
    pos = 2;
    command_len = pos;
    while (pos < length && pos - command_len < 4 &&
           ((line[pos] >= 'A' && line[pos] <= 'Z') ||
            (line[pos] >= '0' && line[pos] <= '9')))
        ++pos;
    if (pos - command_len != 4 || pos >= length || line[pos] != '=') return 0;
    memcpy(reply->command, line + command_len, 4);
    pos++;
    parameter_start = pos;
    while (pos < length && line[pos] != '\r' && line[pos] != '\n') {
        unsigned char c = (unsigned char)line[pos];
        if (c < 0x20 || c >= 0x7F) return 0;
        ++pos;
    }
    parameter_len = pos - parameter_start;
    if (parameter_len >= sizeof(reply->parameter)) return 0;
    memcpy(reply->parameter, line + parameter_start, parameter_len);
    reply->parameter[parameter_len] = '\0';
    if (pos < length && line[pos] == '\r') ++pos;
    if (pos < length && line[pos] == '\n') ++pos;
    if (pos != length) return 0;

    if (ascii_equals(reply->parameter, "ERR1")) reply->error_code = 1;
    else if (ascii_equals(reply->parameter, "ERR2")) reply->error_code = 2;
    else if (ascii_equals(reply->parameter, "ERR3")) reply->error_code = 3;
    else if (ascii_equals(reply->parameter, "ERR4")) reply->error_code = 4;
    return 1;
}

int prj_pjlink_parse_reply(const char *line, PrjPjReply *reply)
{
    return line != NULL ? prj_pjlink_parse_reply_n(line, strlen(line), reply) : 0;
}

int prj_pjlink_reply_matches(const PrjPjReply *reply, const char *command)
{
    return reply != NULL && command != NULL &&
           ascii_equals(reply->command, command);
}

static PrjQuery query_for_command(const char *command)
{
    if (ascii_equals(command, "POWR")) return PRJ_Q_POWER;
    if (ascii_equals(command, "INPT")) return PRJ_Q_INPUT;
    if (ascii_equals(command, "INST")) return PRJ_Q_INPUTS;
    if (ascii_equals(command, "ERST")) return PRJ_Q_ERST;
    if (ascii_equals(command, "LAMP")) return PRJ_Q_LAMP;
    if (ascii_equals(command, "NAME")) return PRJ_Q_NAME;
    if (ascii_equals(command, "INF1")) return PRJ_Q_MANUFACTURER;
    if (ascii_equals(command, "INF2")) return PRJ_Q_PRODUCT;
    if (ascii_equals(command, "INFO")) return PRJ_Q_INFO;
    if (ascii_equals(command, "CLSS")) return PRJ_Q_CLASS;
    return PRJ_Q_COUNT;
}

static int hex_byte(const char *text, int *value);

static int parse_input_code(const char **p, int *code)
{
    int value;
    if (!hex_byte(*p, &value)) return 0;
    *p += 2;
    *code = value;
    return 1;
}

PrjPjResult prj_pjl_apply(PrjPjlStatus *status, const PrjPjReply *reply)
{
    PrjQuery q;
    const char *p;
    unsigned int value;

    if (status == NULL || reply == NULL) return PRJ_PJ_MALFORMED;
    q = query_for_command(reply->command);
    if (q == PRJ_Q_COUNT) return PRJ_PJ_MALFORMED;
    if (reply->error_code) {
        status->query[q] = reply->error_code == 1 ? PRJ_STATE_UNSUPPORTED
                                                   : PRJ_STATE_FAILED;
        ++status->error_responses;
        return (PrjPjResult)reply->error_code;
    }

    /* 已识别命令但值非法：标记读取失败，不能伪装成“尚未测试”。 */
    status->query[q] = PRJ_STATE_FAILED;
    p = reply->parameter;
    if (q == PRJ_Q_POWER) {
        if (!ascii_number(&p, &value, 1, 1) || *p != '\0' || value > 3)
            return PRJ_PJ_MALFORMED;
        status->power = (int)value;
    } else if (q == PRJ_Q_INPUT) {
        if (!parse_input_code(&p, &status->input) || *p != '\0')
            return PRJ_PJ_MALFORMED;
    } else if (q == PRJ_Q_INPUTS) {
        int count = 0;
        while (*p) {
            int code = 0;
            if (count >= PRJ_MAX_INPUTS || !parse_input_code(&p, &code))
                return PRJ_PJ_MALFORMED;
            status->inputs[count++] = code;
            if (*p == ' ') ++p;
            else if (*p != '\0') return PRJ_PJ_MALFORMED;
        }
        if (count == 0) return PRJ_PJ_MALFORMED;
        status->input_count = count;
    } else if (q == PRJ_Q_ERST) {
        int i;
        if (strlen(p) != 6) return PRJ_PJ_MALFORMED;
        for (i = 0; i < 6; ++i) {
            if (p[i] < '0' || p[i] > '2') return PRJ_PJ_MALFORMED;
            status->erst[i] = p[i] - '0';
        }
        memcpy(status->raw_erst, p, 6);
        status->raw_erst[6] = '\0';
        status->erst_known = 1;
    } else if (q == PRJ_Q_LAMP) {
        int count = 0;
        while (*p) {
            unsigned int hours, lit;
            if (count >= PRJ_MAX_LAMPS ||
                !ascii_number(&p, &hours, 1, 5) || *p != ' ')
                return PRJ_PJ_MALFORMED;
            ++p;
            if (!ascii_number(&p, &lit, 1, 1) || lit > 1)
                return PRJ_PJ_MALFORMED;
            status->lamps[count].hours = hours;
            status->lamps[count].lit = (int)lit;
            ++count;
            if (*p == ' ') ++p;
            else if (*p != '\0') return PRJ_PJ_MALFORMED;
        }
        if (count == 0) return PRJ_PJ_MALFORMED;
        status->lamp_count = count;
    } else if (q == PRJ_Q_NAME) {
        copy_ascii(status->name, sizeof(status->name), p);
    } else if (q == PRJ_Q_MANUFACTURER) {
        copy_ascii(status->manufacturer, sizeof(status->manufacturer), p);
    } else if (q == PRJ_Q_PRODUCT) {
        copy_ascii(status->product, sizeof(status->product), p);
    } else if (q == PRJ_Q_INFO) {
        copy_ascii(status->info, sizeof(status->info), p);
    } else if (q == PRJ_Q_CLASS) {
        if (!ascii_number(&p, &value, 1, 1) || *p != '\0')
            return PRJ_PJ_MALFORMED;
        status->pj_class = (int)value;
    }
    status->query[q] = q == PRJ_Q_ERST && prj_pjl_max_error(status) == 1
                           ? PRJ_STATE_WARNING
                           : q == PRJ_Q_ERST && prj_pjl_max_error(status) == 2
                                 ? PRJ_STATE_ERROR
                                 : PRJ_STATE_NORMAL;
    ++status->valid_responses;
    return PRJ_PJ_OK;
}

int prj_pjl_input_allowed(const PrjPjlStatus *status, int code)
{
    int i;
    if (status == NULL || status->query[PRJ_Q_INPUTS] != PRJ_STATE_NORMAL)
        return 0;
    for (i = 0; i < status->input_count; ++i) {
        if (status->inputs[i] == code) return 1;
    }
    return 0;
}

int prj_pjl_max_error(const PrjPjlStatus *status)
{
    int i;
    int maximum = 0;
    if (status == NULL || !status->erst_known) return 0;
    for (i = 0; i < 6; ++i) {
        if (status->erst[i] > maximum) maximum = status->erst[i];
    }
    return maximum;
}

const wchar_t *prj_state_text(PrjState state)
{
    switch (state) {
    case PRJ_STATE_NOT_CONFIGURED: return L"未配置";
    case PRJ_STATE_UNSUPPORTED: return L"设备不支持";
    case PRJ_STATE_FAILED: return L"读取失败";
    case PRJ_STATE_NORMAL: return L"正常/已获得有效数据";
    case PRJ_STATE_WARNING: return L"警告";
    case PRJ_STATE_ERROR: return L"错误";
    case PRJ_STATE_NOT_TESTED:
    default: return L"未测试";
    }
}

int prj_input_write_allowed(PrjMatch match, const PrjPjlStatus *status, int code)
{
    return match == PRJ_MATCH_UNIQUE && prj_pjl_input_allowed(status, code);
}

int prj_ddc_value_allowed(int maximum, int value)
{
    return maximum > 0 && maximum <= 65535 && value >= 0 && value <= maximum;
}

int prj_level_write_allowed(PrjMatch match, int maximum, int value)
{
    return match == PRJ_MATCH_UNIQUE && prj_ddc_value_allowed(maximum, value);
}

static int hex_byte(const char *text, int *value)
{
    int i;
    int result = 0;
    for (i = 0; i < 2; ++i) {
        char c = text[i];
        int digit;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else return 0;
        result = result * 16 + digit;
    }
    *value = result;
    return 1;
}

static const char *find_vcp_section(const char *capabilities)
{
    const char *p = capabilities;
    while (*p) {
        if ((p[0] == 'v' || p[0] == 'V') &&
            (p[1] == 'c' || p[1] == 'C') &&
            (p[2] == 'p' || p[2] == 'P')) {
            const char *next = p + 3;
            while (*next == ' ') ++next;
            if (*next == '(') return next + 1;
        }
        ++p;
    }
    return NULL;
}

int prj_ddc_cap_supports(const char *capabilities, unsigned char vcp_code)
{
    const char *p = find_vcp_section(capabilities);
    char expected[3];
    int depth = 0;
    if (p == NULL) return 0;
    snprintf(expected, sizeof(expected), "%02X", vcp_code);
    /* 只扫描 vcp(...) 的第一层；60(...) 内是输入值，不是 VCP 代码。 */
    while (*p) {
        if (*p == ')') {
            if (depth == 0) break;
            --depth;
            ++p;
            continue;
        }
        if (*p == '(') {
            ++depth;
            ++p;
            continue;
        }
        if (depth == 0) {
            while (*p == ' ') ++p;
            if (p[0] == expected[0] && p[1] == expected[1] &&
                (p[2] == ' ' || p[2] == '(' || p[2] == ')' || p[2] == '\0'))
                return 1;
        }
        ++p;
    }
    return 0;
}

/* 统一比较绝对 GetTickCount 截止时间；无符号差值兼容约 49.7 天回绕。 */
unsigned int prj_time_remaining(unsigned int now, unsigned int deadline)
{
    unsigned int remaining = deadline - now;
    return remaining < 0x80000000u ? remaining : 0;
}

int prj_time_reached(unsigned int now, unsigned int deadline)
{
    return prj_time_remaining(now, deadline) == 0;
}

int prj_ddc_input_declared(const char *capabilities, int code)
{
    const char *p = find_vcp_section(capabilities);
    if (p == NULL) return 0;
    while (*p) {
        int vcp;
        while (*p == ' ' || *p == '(') ++p;
        if (hex_byte(p, &vcp) && p[2] == '(' && vcp == 0x60) {
            p += 3;
            while (*p && *p != ')') {
                int declared;
                while (*p == ' ') ++p;
                if (hex_byte(p, &declared) &&
                    (p[2] == ' ' || p[2] == ')' || p[2] == '\0')) {
                    if (declared == code) return 1;
                }
                ++p;
            }
        }
        ++p;
    }
    return 0;
}
