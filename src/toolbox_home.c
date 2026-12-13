#include "toolbox_home.h"
#include "network_ui.h"
#include "projector_ui.h"

#define HOME_CLASS L"ITDesktopToolboxHome"
#define HOME_TITLE L"桌面运维工具箱 v2.0"
#define ID_HOME_PRINTER 3001
#define ID_HOME_NETWORK 3002
#define ID_HOME_PROJECTOR 3004
#define ID_HOME_EXIT    3003

typedef struct HomeWindow {
    HWND hwnd;
    HFONT title_font;
    HFONT subtitle_font;
    HFONT button_font;
    HBRUSH brush;
} HomeWindow;

static HomeWindow home;

int printer_app_main(HINSTANCE instance, int show_command);

static LRESULT CALLBACK home_proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    switch (message) {
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    case WM_COMMAND:
        if (LOWORD(wp) == ID_HOME_PRINTER) {
            ShowWindow(hwnd, SW_HIDE);
            printer_app_main(GetModuleHandleW(NULL), SW_SHOWNORMAL);
            ShowWindow(hwnd, SW_SHOW);
        } else if (LOWORD(wp) == ID_HOME_NETWORK) {
            EnableWindow(hwnd, FALSE);
            network_ui_show(GetModuleHandleW(NULL), hwnd);
        } else if (LOWORD(wp) == ID_HOME_PROJECTOR) {
            EnableWindow(hwnd, FALSE);
            projector_ui_show(GetModuleHandleW(NULL), hwnd);
        } else if (LOWORD(wp) == ID_HOME_EXIT) {
            if (network_ui_is_open() || projector_ui_is_open()) {
                MessageBoxW(hwnd, L"请先关闭已打开的诊断窗口，再退出工具箱。",
                            HOME_TITLE, MB_ICONINFORMATION | MB_OK);
            } else {
                DestroyWindow(hwnd);
            }
        }
        return 0;
    case WM_CLOSE:
        if (network_ui_is_busy() || projector_ui_is_busy()) {
            MessageBoxW(hwnd, L"诊断或设备操作仍在进行，请等待完成后再退出。",
                        HOME_TITLE, MB_ICONINFORMATION | MB_OK);
            return 0;
        }
        if (network_ui_is_open() || projector_ui_is_open()) {
            MessageBoxW(hwnd, L"请先关闭已打开的诊断窗口，再退出工具箱。",
                        HOME_TITLE, MB_ICONINFORMATION | MB_OK);
            return 0;
        }
        DestroyWindow(hwnd);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE && IsWindow(hwnd) &&
            !network_ui_is_open() && !projector_ui_is_open()) {
            EnableWindow(hwnd, TRUE);
        }
        return 0;
    case WM_DESTROY:
        if (home.title_font) DeleteObject(home.title_font);
        if (home.subtitle_font) DeleteObject(home.subtitle_font);
        if (home.button_font) DeleteObject(home.button_font);
        if (home.brush) DeleteObject(home.brush);
        home.hwnd = NULL;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wp, lp);
}

static HWND home_control(const wchar_t *text, int x, int y, int w, int h,
                         DWORD style, int id)
{
    return CreateWindowExW(0, id == ID_HOME_PRINTER || id == ID_HOME_NETWORK ||
                                  id == ID_HOME_PROJECTOR || id == ID_HOME_EXIT
                              ? L"BUTTON" : L"STATIC",
                           text, WS_CHILD | WS_VISIBLE | style,
                           x, y, w, h, home.hwnd, (HMENU)(INT_PTR)id,
                           GetModuleHandleW(NULL), NULL);
}

int toolbox_home_show(HINSTANCE instance, int show_command)
{
    WNDCLASSW wc;
    MSG msg;
    RECT area;
    int x, y, window_width, narrow, window_height;

    ZeroMemory(&home, sizeof(home));
    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = home_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = HOME_CLASS;
    RegisterClassW(&wc);

    home.title_font = CreateFontW(-30, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                  CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                  DEFAULT_PITCH | FF_DONTCARE,
                                  L"Microsoft YaHei UI");
    home.subtitle_font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                     CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                     DEFAULT_PITCH | FF_DONTCARE,
                                     L"Microsoft YaHei UI");
    home.button_font = CreateFontW(-19, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                   CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                   DEFAULT_PITCH | FF_DONTCARE,
                                   L"Microsoft YaHei UI");
    home.brush = CreateSolidBrush(RGB(255, 255, 255));

    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    narrow = area.right - area.left < 980;
    window_width = narrow ? area.right - area.left - 20 : 960;
    window_height = narrow ? 570 : 450;
    if (window_width > area.right - area.left)
        window_width = area.right - area.left;
    if (window_height > area.bottom - area.top)
        window_height = area.bottom - area.top;
    x = area.left + ((area.right - area.left - window_width) / 2);
    y = area.top + ((area.bottom - area.top - window_height) / 2);
    if (x < area.left) x = area.left;
    if (y < area.top) y = area.top;
    home.hwnd = CreateWindowExW(0, HOME_CLASS, HOME_TITLE,
                                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU |
                                    WS_MINIMIZEBOX,
                                x, y, window_width, window_height,
                                NULL, NULL, instance, NULL);
    if (!home.hwnd) return 1;

    SendMessageW(home_control(L"桌面运维工具箱", 42, 34, 560, 46, 0, 0),
                 WM_SETFONT, (WPARAM)home.title_font, TRUE);
    SendMessageW(home_control(L"选择需要处理的问题。检测不需要管理员权限；修复操作会单独请求确认。",
                             42, 88, 850, 30, 0, 0),
                 WM_SETFONT, (WPARAM)home.subtitle_font, TRUE);

    SendMessageW(home_control(L"打印机修复\r\n重启打印服务、检查队列与设备状态",
                              42, 142, narrow ? window_width - 84 : 272,
                              narrow ? 86 : 116, BS_PUSHBUTTON | BS_MULTILINE,
                              ID_HOME_PRINTER),
                 WM_SETFONT, (WPARAM)home.button_font, TRUE);
    SendMessageW(home_control(L"网络诊断\r\n检查网卡、DHCP、网关、DNS 和公网",
                              narrow ? 42 : 344, narrow ? 240 : 142,
                              narrow ? window_width - 84 : 272,
                              narrow ? 86 : 116, BS_PUSHBUTTON | BS_MULTILINE,
                              ID_HOME_NETWORK),
                 WM_SETFONT, (WPARAM)home.button_font, TRUE);
    SendMessageW(home_control(L"投影仪诊断\r\n识别显示设备、检查信号与颜色线索",
                              narrow ? 42 : 646, narrow ? 338 : 142,
                              narrow ? window_width - 84 : 272,
                              narrow ? 86 : 116, BS_PUSHBUTTON | BS_MULTILINE,
                              ID_HOME_PROJECTOR),
                 WM_SETFONT, (WPARAM)home.button_font, TRUE);
    SendMessageW(home_control(L"退出", narrow ? 42 : 814,
                              narrow ? 450 : 330, 104, 36, BS_PUSHBUTTON,
                              ID_HOME_EXIT),
                 WM_SETFONT, (WPARAM)home.subtitle_font, TRUE);

    ShowWindow(home.hwnd, show_command);
    UpdateWindow(home.hwnd);

    while (GetMessageW(&msg, NULL, 0, 0)) {
        if (msg.message == WM_QUIT) break;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
