#include "network.h"
#include "network_ui.h"
#include "repair_log.h"

#include <commctrl.h>
#include <shellapi.h>
#include <commdlg.h>

#define NET_CLASS L"ITDesktopNetworkDiagnosticWindow"
#define NET_TITLE L"网络诊断 - 桌面运维工具箱"

#define ID_NET_DIAGNOSE 2001
#define ID_NET_FLUSH    2002
#define ID_NET_DHCP     2003
#define ID_NET_ADAPTER  2004
#define ID_NET_ADVANCED 2005
#define ID_NET_COPY     2006
#define ID_NET_SAVE     2007
#define ID_NET_CLOSE    2008
#define ID_NET_RESULT   2009
#define ID_NET_PROGRESS 2010

#define WM_NET_PROGRESS (WM_APP + 20)
#define WM_NET_DONE     (WM_APP + 21)

typedef struct NetWindow {
    HWND hwnd;
    HWND parent;
    HWND result;
    HWND status;
    HWND progress;
    HWND buttons[8];
    HFONT font;
    HFONT title_font;
    HBRUSH brush;
    RepairContext context;
    NetworkReport report;
    HANDLE worker;
    int running;
    int diagnosed;
    int advanced_armed;
    int pending_kind;
} NetWindow;

static NetWindow net;

static void append_text(const wchar_t *text)
{
    int length = GetWindowTextLengthW(net.result);
    SendMessageW(net.result, EM_SETSEL, length, length);
    SendMessageW(net.result, EM_REPLACESEL, FALSE, (LPARAM)text);
    SendMessageW(net.result, EM_REPLACESEL, FALSE, (LPARAM)L"\r\n");
}

static void set_status(const wchar_t *text)
{
    SetWindowTextW(net.status, text);
}

static void set_actions_enabled(int enabled)
{
    int i;
    for (i = 0; i < 8; ++i) {
        EnableWindow(net.buttons[i], enabled && !net.running);
    }
    if (enabled && !net.running) {
        if (!net.diagnosed) {
            EnableWindow(net.buttons[1], FALSE);
            EnableWindow(net.buttons[2], FALSE);
            EnableWindow(net.buttons[3], FALSE);
            EnableWindow(net.buttons[4], FALSE);
        } else if (!net.report.target_confirmed || net.report.if_index == 0) {
            EnableWindow(net.buttons[2], FALSE);
            EnableWindow(net.buttons[3], FALSE);
        }
    }
}

int network_ui_is_open(void)
{
    return net.hwnd != NULL && IsWindow(net.hwnd);
}

int network_ui_is_busy(void)
{
    return network_ui_is_open() && net.running;
}

static void progress_callback(const wchar_t *message, void *data);

static DWORD WINAPI task_worker(LPVOID parameter)
{
    int kind = (int)(INT_PTR)parameter;
    DWORD result = ERROR_SUCCESS;

    if (kind == ID_NET_DIAGNOSE) {
        if (net.context.log_file != NULL || net.context.summary != NULL) {
            repair_log_end(&net.context);
            repair_summary_free(&net.context);
        }
        network_report_init(&net.report);
        repair_context_init(&net.context);
        net.context.user_data = net.hwnd;
        net.context.progress = progress_callback;
        repair_log_begin(&net.context);
        network_load_config(&net.report, &net.context);
        network_collect_adapter(&net.report, &net.context);
        network_probe(&net.report, &net.context);
        network_write_summary(&net.report, &net.context);
    } else if (kind == ID_NET_FLUSH) {
        network_repair_flush(&net.report, &net.context);
    } else if (kind == ID_NET_DHCP) {
        network_repair_dhcp(&net.report, &net.context);
    } else if (kind == ID_NET_ADAPTER) {
        network_repair_restart_adapter(&net.report, &net.context);
    } else if (kind == ID_NET_ADVANCED) {
        network_repair_winsock(&net.context);
    }
    if (kind != ID_NET_DIAGNOSE) {
        network_collect_adapter(&net.report, &net.context);
        ZeroMemory(&net.report.conclusion, sizeof(net.report.conclusion));
        net.report.diagnosis_current = 0;
        net.diagnosed = 0;
    }
    PostMessageW(net.hwnd, WM_NET_DONE, result, (LPARAM)kind);
    return result;
}

static void start_task(int kind)
{
    net.pending_kind = kind;
    net.running = 1;
    set_actions_enabled(FALSE);
    net.worker = CreateThread(NULL, 0, task_worker,
                              (LPVOID)(INT_PTR)kind, 0, NULL);
    if (net.worker == NULL) {
        net.running = 0;
        set_actions_enabled(TRUE);
        if (!net.diagnosed) EnableWindow(net.buttons[0], TRUE);
        set_status(L"无法启动后台任务，请重新打开程序。");
    }
}

static void progress_callback(const wchar_t *message, void *data)
{
    HWND hwnd = (HWND)data;
    if (IsWindow(hwnd)) {
        SendMessageW(hwnd, WM_NET_PROGRESS, 0, (LPARAM)message);
    }
}

static void copy_report(void)
{
    int length = GetWindowTextLengthW(net.result);
    HGLOBAL memory;
    wchar_t *text;
    if (!OpenClipboard(net.hwnd)) return;
    EmptyClipboard();
    memory = GlobalAlloc(GMEM_MOVEABLE, (length + 1) * sizeof(wchar_t));
    if (memory != NULL) {
        text = (wchar_t *)GlobalLock(memory);
        if (text != NULL) {
            GetWindowTextW(net.result, text, length + 1);
            GlobalUnlock(memory);
            SetClipboardData(CF_UNICODETEXT, memory);
        } else {
            GlobalFree(memory);
        }
    }
    CloseClipboard();
    set_status(L"诊断结果已复制，可以粘贴给 IT 或网络管理员。");
}

static void save_report(void)
{
    wchar_t path[MAX_PATH] = {0};
    OPENFILENAMEW dialog;
    SYSTEMTIME now;
    GetLocalTime(&now);
    _snwprintf(path, MAX_PATH, L"network-report_%04u%02u%02u_%02u%02u%02u.txt",
               now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
    ZeroMemory(&dialog, sizeof(dialog));
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = net.hwnd;
    dialog.lpstrFilter = L"文本报告 (*.txt)\0*.txt\0所有文件 (*.*)\0*.*\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    dialog.lpstrDefExt = L"txt";
    if (!GetSaveFileNameW(&dialog)) return;
    if (network_save_text_report(&net.report, &net.context, path) == ERROR_SUCCESS) {
        wchar_t parameters[MAX_PATH + 32];
        HINSTANCE opened;
        append_text(L"报告已保存。");
        set_status(path);
        _snwprintf(parameters, MAX_PATH + 32, L"/select,\"%s\"", path);
        parameters[MAX_PATH + 31] = L'\0';
        opened = ShellExecuteW(net.hwnd, L"open", L"explorer.exe",
                                parameters, NULL, SW_SHOWNORMAL);
        if ((INT_PTR)opened <= 32) {
            append_text(path);
        }
    } else {
        MessageBoxW(net.hwnd, L"报告保存失败，请使用“复制结果”。",
                    NET_TITLE, MB_ICONWARNING | MB_OK);
    }
}

static void run_repair(int kind)
{
    if (net.running) return;
    if (kind == ID_NET_ADVANCED && !net.advanced_armed) {
        if (MessageBoxW(net.hwnd,
                        L"高级修复将重置 Winsock 网络目录。\n\n"
                        L"这可能影响 VPN、虚拟机、抓包或专用网络客户端，通常需要重启。\n"
                        L"本版本不执行 TCP/IP 重置，也不修改静态 IP、DNS 或路由。\n\n"
                        L"是否继续？",
                        L"高级网络重置", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) {
            return;
        }
        net.advanced_armed = 1;
    }

    if ((kind == ID_NET_DHCP || kind == ID_NET_ADAPTER) &&
        (!net.report.target_confirmed || net.report.if_index == 0)) {
        MessageBoxW(net.hwnd,
                    L"当前有多个活动网卡，或系统路由没有确认本次诊断使用的物理网卡。\n\n"
                    L"为避免重启、续订错误的连接，本项已禁用。请先禁用无关的 VPN、虚拟机网卡、"
                    L"无线连接或其他有线网卡，再重新诊断。\n"
                    L"ARP/DNS 缓存刷新和高级 Winsock 重置不绑定网卡，仍可使用。",
                    NET_TITLE, MB_ICONINFORMATION | MB_OK);
        return;
    }

    if (kind == ID_NET_ADAPTER) {
        wchar_t prompt[768];
        _snwprintf(prompt, 768,
                   L"将禁用并重新启用以下网卡，期间会短暂断网：\n\n%s（%s）\n接口索引：%lu；类型：%s\n\n"
                   L"如果你正在通过远程桌面或该网卡进行远程协助，连接可能中断。\n\n是否继续？",
                   net.report.adapter_name, net.report.adapter_description,
                   net.report.if_index,
                   net.report.adapter_wireless ? L"无线局域网" : L"有线/其他物理接口");
        prompt[767] = L'\0';
        if (MessageBoxW(net.hwnd, prompt, L"重启网卡",
                        MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) {
            return;
        }
    }

    set_status(L"正在执行修复，可能出现短暂断网...");
    start_task(kind);
}

static LRESULT CALLBACK net_proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    switch (message) {
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    case WM_NET_PROGRESS:
        if (lp) append_text((const wchar_t *)lp);
        return 0;
    case WM_NET_DONE: {
        int kind = (int)(INT_PTR)lp;
        size_t length = net.context.summary ? wcslen(net.context.summary) : 0;
        wchar_t *text = (wchar_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                                             (length + 1024) * sizeof(wchar_t));
        net.running = 0;
        if (kind == ID_NET_DIAGNOSE) net.diagnosed = 1;
        if (kind != ID_NET_DIAGNOSE) {
            append_text(L"网卡信息已刷新；旧诊断结论已失效，请重新点击“开始诊断”。");
        }
        if (text != NULL) {
            _snwprintf(text, length + 1023, L"%s\r\n日志：%s",
                       net.context.summary ? net.context.summary : L"",
                       net.context.log_path);
            text[length + 1023] = L'\0';
            append_text(text);
            HeapFree(GetProcessHeap(), 0, text);
        }
        set_status(kind == ID_NET_DIAGNOSE
                       ? L"诊断完成。请查看结论；修复后建议重新诊断。"
                       : L"修复步骤已结束，旧结论已失效。请重新开始诊断。");
        if (kind != ID_NET_DIAGNOSE && net.context.summary != NULL) {
            net.context.summary[0] = L'\0';
        }
        SendMessageW(net.progress, PBM_SETMARQUEE, FALSE, 0);
        ShowWindow(net.progress, SW_HIDE);
        set_actions_enabled(TRUE);
        if (net.worker) {
            CloseHandle(net.worker);
            net.worker = NULL;
        }
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_NET_DIAGNOSE:
            if (!net.running) {
                SetWindowTextW(net.result, L"");
                ShowWindow(net.progress, SW_SHOW);
                SendMessageW(net.progress, PBM_SETMARQUEE, TRUE, 40);
                set_status(L"正在分层检测，请稍候...");
                start_task(ID_NET_DIAGNOSE);
            }
            return 0;
        case ID_NET_FLUSH:
        case ID_NET_DHCP:
        case ID_NET_ADAPTER:
        case ID_NET_ADVANCED:
            if (net.diagnosed) run_repair(LOWORD(wp));
            return 0;
        case ID_NET_COPY:
            copy_report();
            return 0;
        case ID_NET_SAVE:
            save_report();
            return 0;
        case ID_NET_CLOSE:
            if (!net.running) DestroyWindow(hwnd);
            return 0;
        }
        return 0;
    case WM_CLOSE:
        if (net.running) {
            MessageBoxW(hwnd, L"诊断仍在进行，请等待完成。", NET_TITLE,
                        MB_ICONINFORMATION | MB_OK);
            return 0;
        }
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        repair_log_end(&net.context);
        repair_summary_free(&net.context);
        if (net.parent != NULL && IsWindow(net.parent)) {
            EnableWindow(net.parent, TRUE);
            SetForegroundWindow(net.parent);
        }
        if (net.font) DeleteObject(net.font);
        if (net.title_font) DeleteObject(net.title_font);
        if (net.brush) DeleteObject(net.brush);
        net.hwnd = NULL;
        return 0;
    }
    return DefWindowProcW(hwnd, message, wp, lp);
}

static HWND control(HWND parent, const wchar_t *cls, const wchar_t *text,
                    DWORD style, int x, int y, int w, int h, int id)
{
    HWND hwnd = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style,
                                x, y, w, h, parent, (HMENU)(INT_PTR)id,
                                GetModuleHandleW(NULL), NULL);
    SendMessageW(hwnd, WM_SETFONT, (WPARAM)net.font, TRUE);
    return hwnd;
}

int network_ui_show(HINSTANCE instance, HWND parent)
{
    WNDCLASSW wc;
    RECT area;
    int x, y;

    if (net.hwnd != NULL && IsWindow(net.hwnd)) {
        ShowWindow(net.hwnd, SW_RESTORE);
        SetForegroundWindow(net.hwnd);
        return 0;
    }
    ZeroMemory(&net, sizeof(net));
    net.parent = parent;
    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = net_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = NET_CLASS;
    RegisterClassW(&wc);

    net.font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    net.title_font = CreateFontW(-24, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                 DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    net.brush = CreateSolidBrush(RGB(255, 255, 255));

    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    x = (area.right - area.left - 820) / 2;
    y = (area.bottom - area.top - 650) / 2;
    net.hwnd = CreateWindowExW(0, NET_CLASS, NET_TITLE,
                               WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                               x < 0 ? 0 : x, y < 0 ? 0 : y, 820, 650,
                               NULL, NULL, instance, NULL);
    if (net.hwnd == NULL) {
        if (parent != NULL && IsWindow(parent)) EnableWindow(parent, TRUE);
        return 1;
    }

    {
        HWND title = control(net.hwnd, L"STATIC", L"网络分层诊断", SS_LEFT,
                             26, 20, 500, 36, 0);
        SendMessageW(title, WM_SETFONT, (WPARAM)net.title_font, TRUE);
    }
    control(net.hwnd, L"STATIC",
            L"依次检查网卡、DHCP、网关、内网、公网 IP、DNS 和 HTTPS；“ping 不通百度”不等于断网。",
            SS_LEFT, 26, 60, 750, 26, 0);
    net.status = control(net.hwnd, L"STATIC", L"点击“开始诊断”。", SS_LEFT,
                         26, 92, 750, 26, 0);
    net.progress = CreateWindowExW(0, PROGRESS_CLASSW, NULL,
                                    WS_CHILD | PBS_MARQUEE,
                                    26, 122, 756, 10, net.hwnd,
                                    (HMENU)(INT_PTR)ID_NET_PROGRESS,
                                    instance, NULL);

    net.result = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                  WS_CHILD | WS_VISIBLE | WS_VSCROLL |
                                  ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                  26, 146, 756, 370, net.hwnd,
                                  (HMENU)(INT_PTR)ID_NET_RESULT, instance, NULL);
    SendMessageW(net.result, WM_SETFONT, (WPARAM)net.font, TRUE);

    net.buttons[0] = control(net.hwnd, L"BUTTON", L"开始诊断",
                             BS_PUSHBUTTON | WS_TABSTOP, 26, 532, 104, 36,
                             ID_NET_DIAGNOSE);
    net.buttons[1] = control(net.hwnd, L"BUTTON", L"刷新 ARP/DNS",
                             BS_PUSHBUTTON | WS_TABSTOP, 140, 532, 124, 36,
                             ID_NET_FLUSH);
    net.buttons[2] = control(net.hwnd, L"BUTTON", L"续订 DHCP",
                             BS_PUSHBUTTON | WS_TABSTOP, 274, 532, 112, 36,
                             ID_NET_DHCP);
    net.buttons[3] = control(net.hwnd, L"BUTTON", L"重启网卡",
                             BS_PUSHBUTTON | WS_TABSTOP, 396, 532, 104, 36,
                             ID_NET_ADAPTER);
    net.buttons[4] = control(net.hwnd, L"BUTTON", L"高级修复",
                             BS_PUSHBUTTON | WS_TABSTOP, 510, 532, 104, 36,
                             ID_NET_ADVANCED);
    net.buttons[5] = control(net.hwnd, L"BUTTON", L"复制结果",
                             BS_PUSHBUTTON | WS_TABSTOP, 624, 532, 76, 36,
                             ID_NET_COPY);
    net.buttons[6] = control(net.hwnd, L"BUTTON", L"保存报告",
                             BS_PUSHBUTTON | WS_TABSTOP, 26, 576, 104, 34,
                             ID_NET_SAVE);
    net.buttons[7] = control(net.hwnd, L"BUTTON", L"关闭",
                             BS_PUSHBUTTON | WS_TABSTOP, 678, 576, 104, 34,
                             ID_NET_CLOSE);

    set_actions_enabled(FALSE);
    EnableWindow(net.buttons[0], TRUE);
    ShowWindow(net.hwnd, SW_SHOW);
    UpdateWindow(net.hwnd);
    return 0;
}
