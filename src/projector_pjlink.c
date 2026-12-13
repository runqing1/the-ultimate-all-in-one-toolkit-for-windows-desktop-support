#include "projector_pjlink.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "repair_log.h"

#define PRJ_PJL_TIMEOUT_MS 1500
#define PRJ_PJL_TOTAL_MS 20000
#define PRJ_PJL_REPLY_CCH 192

static int winsock_started;

static void ensure_winsock(void)
{
    WSADATA data;
    if (!winsock_started && WSAStartup(MAKEWORD(2, 2), &data) == 0)
        winsock_started = 1;
}

static DWORD now_ms(void)
{
    return GetTickCount();
}

static int expired(DWORD deadline)
{
    return prj_time_reached(now_ms(), deadline);
}

static SOCKET connect_device(const PrjDevice *device, DWORD deadline,
                             DWORD *error)
{
    SOCKET sock;
    u_long nonblock = 1;
    struct sockaddr_in address;
    char narrow[16];
    int result;
    if (device == NULL || !device->host_valid || device->host[0] == L'\0' ||
        device->port <= 0) {
        *error = ERROR_INVALID_PARAMETER;
        return INVALID_SOCKET;
    }
    if (WideCharToMultiByte(CP_ACP, 0, device->host, -1, narrow,
                            sizeof(narrow), NULL, NULL) == 0) {
        *error = GetLastError();
        return INVALID_SOCKET;
    }

    ensure_winsock();
    sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) {
        *error = WSAGetLastError();
        return INVALID_SOCKET;
    }
    ZeroMemory(&address, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons((u_short)device->port);
    address.sin_addr.s_addr = inet_addr(narrow);

    ioctlsocket(sock, FIONBIO, &nonblock);
    result = connect(sock, (SOCKADDR *)&address, sizeof(address));
    if (result == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) {
        fd_set write_set;
        fd_set error_set;
        struct timeval timeout;
        DWORD remaining = prj_time_remaining(now_ms(), deadline);
        if (remaining > PRJ_PJL_TIMEOUT_MS) remaining = PRJ_PJL_TIMEOUT_MS;
        if (remaining == 0) {
            *error = WSAETIMEDOUT;
            closesocket(sock);
            return INVALID_SOCKET;
        }
        FD_ZERO(&write_set);
        FD_ZERO(&error_set);
        FD_SET(sock, &write_set);
        FD_SET(sock, &error_set);
        timeout.tv_sec = (long)(remaining / 1000);
        timeout.tv_usec = (long)(remaining % 1000) * 1000;
        result = select(0, NULL, &write_set, &error_set, &timeout);
        if (result <= 0 || FD_ISSET(sock, &error_set)) {
            *error = result == 0 ? WSAETIMEDOUT : WSAGetLastError();
            closesocket(sock);
            return INVALID_SOCKET;
        }
        {
            int socket_error = 0;
            int length = sizeof(socket_error);
            if (getsockopt(sock, SOL_SOCKET, SO_ERROR,
                           (char *)&socket_error, &length) != 0 ||
                socket_error != 0) {
                *error = socket_error != 0 ? socket_error : WSAGetLastError();
                closesocket(sock);
                return INVALID_SOCKET;
            }
        }
    } else if (result == SOCKET_ERROR) {
        *error = WSAGetLastError();
        closesocket(sock);
        return INVALID_SOCKET;
    }
    /* 保持非阻塞，后续 send/recv 全部由 select 和绝对期限约束。 */
    return sock;
}

static int send_all(SOCKET sock, const char *command, DWORD deadline,
                    DWORD *error)
{
    size_t length = strlen(command);
    size_t sent = 0;
    while (sent < length) {
        int result;
        fd_set write_set;
        struct timeval timeout;
        DWORD remaining;
        if (expired(deadline)) {
            *error = WSAETIMEDOUT;
            return 0;
        }
        FD_ZERO(&write_set);
        FD_SET(sock, &write_set);
        remaining = prj_time_remaining(now_ms(), deadline);
        if (remaining > PRJ_PJL_TIMEOUT_MS) remaining = PRJ_PJL_TIMEOUT_MS;
        timeout.tv_sec = (long)(remaining / 1000);
        timeout.tv_usec = (long)(remaining % 1000) * 1000;
        result = select(0, NULL, &write_set, NULL, &timeout);
        if (result <= 0) {
            *error = result == 0 ? WSAETIMEDOUT : WSAGetLastError();
            return 0;
        }
        result = send(sock, command + sent, (int)(length - sent), 0);
        if (result > 0) {
            sent += (size_t)result;
            continue;
        }
        *error = result == 0 ? WSAECONNRESET : WSAGetLastError();
        return 0;
    }
    return 1;
}

static int receive_line(SOCKET sock, char *line, size_t cch, DWORD deadline,
                        DWORD *error)
{
    size_t used = 0;
    DWORD start = now_ms();
    if (cch < 3) return 0;
    for (;;) {
        fd_set read_set;
        struct timeval timeout;
        DWORD remaining;
        DWORD elapsed;
        DWORD total_remaining;
        int result;
        DWORD current = now_ms();
        if (expired(deadline)) {
            *error = WSAETIMEDOUT;
            return 0;
        }
        elapsed = current - start;
        if (elapsed >= PRJ_PJL_TIMEOUT_MS) {
            *error = WSAETIMEDOUT;
            return 0;
        }
        total_remaining = prj_time_remaining(current, deadline);
        remaining = PRJ_PJL_TIMEOUT_MS - elapsed;
        if (remaining > total_remaining) remaining = total_remaining;
        if (remaining == 0) {
            *error = WSAETIMEDOUT;
            return 0;
        }
        FD_ZERO(&read_set);
        FD_SET(sock, &read_set);
        timeout.tv_sec = (long)(remaining / 1000);
        timeout.tv_usec = (long)(remaining % 1000) * 1000;
        result = select(0, &read_set, NULL, NULL, &timeout);
        if (result == 0) {
            *error = WSAETIMEDOUT;
            return 0;
        }
        if (result < 0) {
            *error = WSAGetLastError();
            return 0;
        }
        result = recv(sock, line + used, 1, 0);
        if (result <= 0) {
            *error = result == 0 ? WSAECONNRESET : WSAGetLastError();
            return 0;
        }
        if (line[used] == '\n' || line[used] == '\r') {
            line[used] = '\0';
            if (used == 0) continue;
            return 1;
        }
        if ((unsigned char)line[used] < 0x20 ||
            (unsigned char)line[used] >= 0x7F) {
            *error = ERROR_INVALID_DATA;
            return 0;
        }
        ++used;
        if (used + 1 >= cch) {
            *error = ERROR_INVALID_DATA;
            return 0;
        }
    }
}

static int read_handshake(SOCKET sock, PrjPjlResult *result, DWORD deadline,
                          DWORD *error)
{
    char line[PRJ_PJL_REPLY_CCH];
    if (!receive_line(sock, line, sizeof(line), deadline, error)) return 0;
    if (strncmp(line, "PJLINK 0", 8) == 0) return 1;
    if (strncmp(line, "PJLINK 1", 8) == 0 ||
        strncmp(line, "PJLINK ERRA", 11) == 0) {
        result->authentication_required = 1;
        *error = ERROR_ACCESS_DENIED;
        return 0;
    }
    *error = ERROR_INVALID_DATA;
    return 0;
}

static int query(SOCKET sock, const char *command, PrjPjlStatus *status,
                 DWORD deadline, RepairContext *log, DWORD *error)
{
    char request[32];
    char line[PRJ_PJL_REPLY_CCH];
    PrjPjReply reply;
    int length = _snprintf(request, sizeof(request), "%%1%s ?\r", command);
    if (length <= 0 || (size_t)length >= sizeof(request)) return 0;
    if (!send_all(sock, request, deadline, error)) return 0;
    if (!receive_line(sock, line, sizeof(line), deadline, error)) return 0;
    if (!prj_pjlink_parse_reply(line, &reply) ||
        !prj_pjlink_reply_matches(&reply, command)) {
        *error = ERROR_INVALID_DATA;
        repair_log(log, L"PJLink malformed response for %S: %S", command, line);
        return 0;
    }
    {
        PrjPjResult applied = prj_pjl_apply(status, &reply);
        repair_log(log, L"PJLink %S: %S -> result=%d", command, reply.parameter,
                   (int)applied);
        return applied == PRJ_PJ_OK || applied == PRJ_PJ_ERR1 ||
               applied == PRJ_PJ_ERR2 || applied == PRJ_PJ_ERR3 ||
               applied == PRJ_PJ_ERR4;
    }
}

void projector_pjlink_query(const PrjDevice *device, PrjPjlStatus *status,
                            PrjPjlResult *result, RepairContext *log)
{
    static const char *commands[] = {
        "POWR", "INPT", "INST", "ERST", "LAMP",
        "NAME", "INF1", "INF2", "INFO", "CLSS"
    };
    DWORD start = now_ms();
    DWORD error = 0;
    SOCKET sock;
    size_t i;

    if (status == NULL || result == NULL) return;
    ZeroMemory(result, sizeof(*result));
    result->connection_state = PRJ_STATE_NOT_TESTED;
    prj_pjl_init(status);
    if (device == NULL || device->host[0] == L'\0') {
        result->connection_state = PRJ_STATE_NOT_CONFIGURED;
        return;
    }

    sock = connect_device(device, start + PRJ_PJL_TOTAL_MS, &error);
    if (sock == INVALID_SOCKET) {
        result->connection_state = result->authentication_required
                                       ? PRJ_STATE_UNSUPPORTED : PRJ_STATE_FAILED;
        result->error_code = error;
        repair_log(log, L"PJLink connect %ls:%d failed: %lu auth=%d",
                   device->host, device->port, error,
                   result->authentication_required);
        return;
    }
    result->connected = 1;
    if (!read_handshake(sock, result, start + PRJ_PJL_TOTAL_MS, &error)) {
        result->connection_state = result->authentication_required
                                       ? PRJ_STATE_UNSUPPORTED : PRJ_STATE_FAILED;
        result->error_code = error;
        closesocket(sock);
        return;
    }
    result->connection_state = PRJ_STATE_NORMAL;

    for (i = 0; i < sizeof(commands) / sizeof(commands[0]); ++i) {
        if (expired(start + PRJ_PJL_TOTAL_MS)) break;
        if (!query(sock, commands[i], status, start + PRJ_PJL_TOTAL_MS,
                   log, &error)) {
            repair_log(log, L"PJLink query %S failed: %lu", commands[i], error);
            if (error == WSAETIMEDOUT || error == WSAECONNRESET ||
                error == WSAECONNABORTED) break;
        } else {
            ++result->queried;
            result->queried = status->valid_responses +
                              status->error_responses;
        }
    }
    closesocket(sock);
}

int projector_pjlink_switch_input(const PrjDevice *device,
                                 const PrjPjlStatus *expected,
                                 int code, PrjPjlResult *result,
                                 RepairContext *log)
{
    DWORD start = now_ms();
    DWORD error = 0;
    SOCKET sock;
    char request[32];
    char line[PRJ_PJL_REPLY_CCH];
    PrjPjReply reply;
    int length;
    PrjPjlStatus fresh;

    if (result == NULL) return 0;
    ZeroMemory(result, sizeof(*result));
    result->connection_state = PRJ_STATE_NOT_TESTED;
    if (!prj_input_write_allowed(PRJ_MATCH_UNIQUE, expected, code)) {
        result->error_code = ERROR_INVALID_PARAMETER;
        return 0;
    }

    sock = connect_device(device, start + PRJ_PJL_TOTAL_MS, &error);
    if (sock == INVALID_SOCKET) {
        result->connection_state = PRJ_STATE_FAILED;
        result->error_code = error;
        return 0;
    }
    if (!read_handshake(sock, result, start + PRJ_PJL_TOTAL_MS, &error)) {
        result->connection_state = PRJ_STATE_FAILED;
        result->error_code = error;
        closesocket(sock);
        return 0;
    }

    length = _snprintf(request, sizeof(request), "%%1INPT %02X\r", code);
    if (length <= 0 ||
        !send_all(sock, request, start + PRJ_PJL_TOTAL_MS, &error) ||
        !receive_line(sock, line, sizeof(line),
                      start + PRJ_PJL_TOTAL_MS, &error) ||
        !prj_pjlink_parse_reply(line, &reply) ||
        !prj_pjlink_reply_matches(&reply, "INPT")) {
        result->error_code = error != 0 ? error : ERROR_INVALID_DATA;
        closesocket(sock);
        return 0;
    }
    result->write_sent = 1;
    result->write_accepted = !reply.error_code &&
                             strcmp(reply.parameter, "OK") == 0;
    repair_log(log, L"PJLink input write %02X response=%S accepted=%d",
               code, reply.parameter, result->write_accepted);
    if (!result->write_accepted) {
        result->error_code = ERROR_INVALID_FUNCTION;
        closesocket(sock);
        return 0;
    }
    closesocket(sock);

    /* 写入后建立新会话回读，避免把 OK 当成画面恢复。 */
    Sleep(300);
    prj_pjl_init(&fresh);
    {
        PrjPjlResult readback;
        ZeroMemory(&readback, sizeof(readback));
        projector_pjlink_query(device, &fresh, &readback, log);
        result->readback_connected = readback.connected;
        result->readback_error = readback.error_code;
        result->connected = readback.connected;
        result->connection_state = readback.connection_state;
        result->error_code = readback.error_code;
        result->queried = readback.queried;
        result->authentication_required = readback.authentication_required;
    }
    result->write_sent = 1;
    result->write_accepted = 1;
    result->current_input_after_write = -1;
    if (fresh.query[PRJ_Q_INPUT] == PRJ_STATE_NORMAL) {
        result->current_input_after_write = fresh.input;
        result->write_confirmed = fresh.input == code;
    }
    return result->write_confirmed;
}
