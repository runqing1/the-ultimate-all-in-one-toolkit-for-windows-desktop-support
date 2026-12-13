#include "projector_testpattern.h"

#define PRJ_PATTERN_COUNT 5
#define ID_PATTERN_PREV 4101
#define ID_PATTERN_NEXT 4102
#define ID_PATTERN_EXIT 4103

typedef struct PatternWindow {
    HWND hwnd;
    HWND label;
    HWND parent;
    HFONT font;
    int index;
} PatternWindow;

static PatternWindow pattern;

static const wchar_t *pattern_name(int index)
{
    switch (index) {
    case 0: return L"1/5 边框与网格：检查四边是否完整、直线是否弯曲、画面是否被裁切";
    case 1: return L"2/5 灰阶：检查暗部是否糊成一片、亮部是否过曝、是否整体发白";
    case 2: return L"3/5 三原色与补色：检查是否偏色、色块是否异常；不能替代校色仪";
    case 3: return L"4/5 文字清晰度：检查对焦、锐度、重影和边缘彩色镶边";
    default: return L"5/5 位置与比例：检查圆形是否变椭圆、画面偏移和梯形变形";
    }
}

static void draw_pattern(HDC dc, const RECT *client)
{
    int width = client->right - client->left;
    int height = client->bottom - client->top;
    int i;
    RECT fill;
    HBRUSH brush;

    fill = *client;
    fill.bottom -= 70;
    brush = CreateSolidBrush(RGB(0, 0, 0));
    FillRect(dc, &fill, brush);
    DeleteObject(brush);

    if (pattern.index == 0 || pattern.index == 4) {
        HPEN pen = CreatePen(PS_SOLID, pattern.index == 0 ? 2 : 1,
                             RGB(230, 230, 230));
        HGDIOBJ old = SelectObject(dc, pen);
        int step;
        if (pattern.index == 0) {
            for (i = 0; i <= 20; ++i) {
                int x = fill.left + width * i / 20;
                int y = fill.top + height * i / 20;
                MoveToEx(dc, x, fill.top, NULL);
                LineTo(dc, x, fill.bottom);
                MoveToEx(dc, fill.left, y, NULL);
                LineTo(dc, fill.right, y);
            }
            step = 24;
        } else {
            int center_x = width / 2;
            int center_y = fill.top + (fill.bottom - fill.top) / 2;
            int radius = height < width ? (fill.bottom - fill.top) / 3
                                        : width / 3;
            (void)step;
            Ellipse(dc, center_x - radius, center_y - radius,
                    center_x + radius, center_y + radius);
            MoveToEx(dc, center_x - radius - 30, center_y, NULL);
            LineTo(dc, center_x + radius + 30, center_y);
            MoveToEx(dc, center_x, center_y - radius - 30, NULL);
            LineTo(dc, center_x, center_y + radius + 30);
        }
        SelectObject(dc, old);
        DeleteObject(pen);
    } else if (pattern.index == 1) {
        for (i = 0; i < 12; ++i) {
            int left = fill.left + width * i / 12;
            int right = fill.left + width * (i + 1) / 12;
            int level = i * 255 / 11;
            RECT cell = {left, fill.top, right, fill.bottom};
            brush = CreateSolidBrush(RGB(level, level, level));
            FillRect(dc, &cell, brush);
            DeleteObject(brush);
        }
    } else if (pattern.index == 2) {
        static const COLORREF colors[6] = {
            RGB(255, 0, 0), RGB(0, 255, 0), RGB(0, 0, 255),
            RGB(0, 255, 255), RGB(255, 0, 255), RGB(255, 255, 0)
        };
        for (i = 0; i < 6; ++i) {
            RECT cell = {fill.left + width * i / 6, fill.top,
                         fill.left + width * (i + 1) / 6, fill.bottom};
            brush = CreateSolidBrush(colors[i]);
            FillRect(dc, &cell, brush);
            DeleteObject(brush);
        }
    } else {
        HFONT font = CreateFontW(-42, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                 DEFAULT_PITCH | FF_DONTCARE,
                                 L"Microsoft YaHei UI");
        HGDIOBJ old = SelectObject(dc, font);
        SetTextColor(dc, RGB(245, 245, 245));
        SetBkMode(dc, TRANSPARENT);
        DrawTextW(dc,
                   L"投影仪文字测试\r\n\r\n"
                   L"会议照明 0123456789\r\n"
                   L"精细文字：桌面运维工具箱\r\n"
                   L"ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghijklmnopqrstuvwxyz",
                   -1, &fill, DT_CENTER | DT_VCENTER | DT_WORDBREAK);
        SelectObject(dc, old);
        DeleteObject(font);
    }

    brush = CreateSolidBrush(RGB(245, 245, 245));
    FillRect(dc, &(RECT){0, fill.bottom, width, height}, brush);
    DeleteObject(brush);
}

static LRESULT CALLBACK pattern_proc(HWND hwnd, UINT message, WPARAM wp,
                                     LPARAM lp)
{
    switch (message) {
    case WM_CREATE: {
        CREATESTRUCTW *create = (CREATESTRUCTW *)lp;
        pattern.font = CreateFontW(-18, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                   CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                   DEFAULT_PITCH | FF_DONTCARE,
                                   L"Microsoft YaHei UI");
        pattern.label = CreateWindowExW(0, L"STATIC", pattern_name(0),
                                        WS_CHILD | WS_VISIBLE | SS_LEFT,
                                        24, 12, 720, 34, hwnd, NULL,
                                        create->hInstance, NULL);
        SendMessageW(pattern.label, WM_SETFONT, (WPARAM)pattern.font, TRUE);
        CreateWindowExW(0, L"BUTTON", L"上一项",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                        24, 52, 100, 34, hwnd, (HMENU)ID_PATTERN_PREV,
                        create->hInstance, NULL);
        CreateWindowExW(0, L"BUTTON", L"下一项",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                        136, 52, 100, 34, hwnd, (HMENU)ID_PATTERN_NEXT,
                        create->hInstance, NULL);
        CreateWindowExW(0, L"BUTTON", L"退出测试图 (Esc)",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                        260, 52, 160, 34, hwnd, (HMENU)ID_PATTERN_EXIT,
                        create->hInstance, NULL);
        return 0;
    }
    case WM_SIZE:
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(hwnd, &paint);
        RECT client;
        GetClientRect(hwnd, &client);
        SetBkColor(dc, RGB(0, 0, 0));
        draw_pattern(dc, &client);
        EndPaint(hwnd, &paint);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            DestroyWindow(hwnd);
        } else if (wp == VK_RIGHT) {
            pattern.index = (pattern.index + 1) % PRJ_PATTERN_COUNT;
            SetWindowTextW(pattern.label, pattern_name(pattern.index));
            InvalidateRect(hwnd, NULL, FALSE);
        } else if (wp == VK_LEFT) {
            pattern.index = (pattern.index + PRJ_PATTERN_COUNT - 1) %
                            PRJ_PATTERN_COUNT;
            SetWindowTextW(pattern.label, pattern_name(pattern.index));
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == ID_PATTERN_EXIT) DestroyWindow(hwnd);
        else if (LOWORD(wp) == ID_PATTERN_NEXT ||
                 LOWORD(wp) == ID_PATTERN_PREV) {
            pattern.index = (pattern.index +
                             (LOWORD(wp) == ID_PATTERN_NEXT ? 1 :
                              PRJ_PATTERN_COUNT - 1)) % PRJ_PATTERN_COUNT;
            SetWindowTextW(pattern.label, pattern_name(pattern.index));
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    case WM_DESTROY:
        if (pattern.font) DeleteObject(pattern.font);
        if (pattern.parent != NULL && IsWindow(pattern.parent))
            EnableWindow(pattern.parent, TRUE);
        pattern.hwnd = NULL;
        return 0;
    }
    return DefWindowProcW(hwnd, message, wp, lp);
}

void projector_testpattern_show(HINSTANCE instance, HWND parent)
{
    WNDCLASSW wc;
    RECT area;
    if (pattern.hwnd != NULL && IsWindow(pattern.hwnd)) {
        SetForegroundWindow(pattern.hwnd);
        return;
    }
    ZeroMemory(&pattern, sizeof(pattern));
    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = pattern_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = L"ITDesktopProjectorTestPattern";
    RegisterClassW(&wc);
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    pattern.parent = parent;
    pattern.hwnd = CreateWindowExW(0, wc.lpszClassName,
                                   L"投影仪测试图 - Esc 退出",
                                   WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU |
                                       WS_MINIMIZEBOX | WS_MAXIMIZEBOX |
                                       WS_SIZEBOX,
                                   area.left, area.top,
                                   area.right - area.left,
                                   area.bottom - area.top,
                                   parent, NULL, instance, NULL);
    if (pattern.hwnd == NULL) return;
    if (parent != NULL) EnableWindow(parent, FALSE);
    ShowWindow(pattern.hwnd, SW_SHOWMAXIMIZED);
    UpdateWindow(pattern.hwnd);
    SetFocus(pattern.hwnd);
}
