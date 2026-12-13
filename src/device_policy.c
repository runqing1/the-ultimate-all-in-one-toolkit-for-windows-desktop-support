#include "device_policy.h"

#include <wctype.h>

static int starts_with_ci(const wchar_t *text, const wchar_t *prefix)
{
    size_t i;
    if (text == NULL || prefix == NULL) {
        return 0;
    }
    for (i = 0; prefix[i] != L'\0'; ++i) {
        wchar_t a = text[i];
        wchar_t b = prefix[i];
        if (a >= L'A' && a <= L'Z') {
            a = (wchar_t)(a - L'A' + L'a');
        }
        if (b >= L'A' && b <= L'Z') {
            b = (wchar_t)(b - L'A' + L'a');
        }
        if (a != b) {
            return 0;
        }
    }
    return 1;
}

unsigned int device_policy_classify(const DeviceSignals *s)
{
    unsigned int hints = DEVICE_HINT_NONE;

    if (s == NULL) {
        return DEVICE_HINT_UNAVAILABLE;
    }
    if (s->paper_jam) hints |= DEVICE_HINT_JAM;
    if (s->paper_out || s->paper_problem) hints |= DEVICE_HINT_PAPER;
    if (s->door_open) hints |= DEVICE_HINT_DOOR;
    if (s->output_bin_full) hints |= DEVICE_HINT_OUTPUT_FULL;
    if (s->toner_low || s->no_toner) hints |= DEVICE_HINT_TONER;
    if (s->offline || s->work_offline || s->server_offline)
        hints |= DEVICE_HINT_OFFLINE;
    if (s->paused) hints |= DEVICE_HINT_PAUSED;
    if (s->user_intervention) hints |= DEVICE_HINT_INTERVENTION;
    if (s->server_unknown) hints |= DEVICE_HINT_SERVER;
    if (s->error) hints |= DEVICE_HINT_UNKNOWN_ERROR;
    if (s->not_available) hints |= DEVICE_HINT_UNAVAILABLE;
    if (s->power_save) hints |= DEVICE_HINT_POWER_SAVE;
    return hints;
}

DevicePortKind device_policy_port_kind(const wchar_t *port_name)
{
    if (port_name == NULL || port_name[0] == L'\0') {
        return DEVICE_PORT_UNKNOWN;
    }
    if (port_name[0] == L'\\' && port_name[1] == L'\\') {
        return DEVICE_PORT_SHARED;
    }
    if (starts_with_ci(port_name, L"USB")) {
        return DEVICE_PORT_USB;
    }
    if (starts_with_ci(port_name, L"IP_") ||
        starts_with_ci(port_name, L"WSD") ||
        starts_with_ci(port_name, L"TCP/IP")) {
        return DEVICE_PORT_NETWORK;
    }
    if (starts_with_ci(port_name, L"LPT") ||
        starts_with_ci(port_name, L"COM")) {
        return DEVICE_PORT_LOCAL;
    }
    return DEVICE_PORT_UNKNOWN;
}

static int valid_host_character(wchar_t c)
{
    if (c < 0x20 || c == L' ' || c == L'<' || c == L'>' || c == L':' ||
        c == L'"' || c == L'|' || c == L'?' || c == L'*') {
        return 0;
    }
    return 1;
}

static int extract_host(const wchar_t *name, wchar_t *host, size_t host_cch)
{
    size_t length = 0;
    size_t start;

    if (name == NULL || host == NULL || host_cch == 0) {
        return 0;
    }
    host[0] = L'\0';
    if (name[0] != L'\\' || name[1] != L'\\' || name[2] == L'\0' ||
        name[2] == L'\\' || name[2] == L'/') {
        return 0;
    }

    start = 2;
    while (name[start + length] != L'\0' &&
           name[start + length] != L'\\' &&
           name[start + length] != L'/') {
        if (!valid_host_character(name[start + length])) {
            return 0;
        }
        ++length;
    }

    if (length == 0 || length >= host_cch) {
        return 0;
    }
    if ((length == 1 && name[start] == L'.') ||
        (length == 2 && name[start] == L'.' && name[start + 1] == L'.')) {
        return 0;
    }

    /* A slash is not a valid UNC separator. */
    if (name[start + length] == L'/') {
        return 0;
    }

    for (size_t i = 0; i < length; ++i) {
        host[i] = name[start + i];
    }
    host[length] = L'\0';
    return 1;
}

int device_policy_shared_host(const wchar_t *printer_name,
                               const wchar_t *server_name,
                               wchar_t *host, size_t host_cch)
{
    if (extract_host(printer_name, host, host_cch)) {
        return 1;
    }
    return extract_host(server_name, host, host_cch);
}
