#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <wtsapi32.h>

#include "repair.h"
#include "repair_log.h"
#include "repair_services.h"
#include "network.h"
#include "toolbox_home.h"

#define APP_WINDOW_CLASS L"CompanyPrinterRepairWindow"
#define APP_WINDOW_TITLE L"打印机修复 - 桌面运维工具箱 v2.0"

#define IDC_STATUS       1001
#define IDC_PROGRESS     1002
#define IDC_RESULT       1003
#define IDC_COPY         1004
#define IDC_LOG          1005
#define IDC_CLOSE        1006
#define IDC_PRINTERS     1007
#define IDC_QUEUE        1008
#define IDC_PREFERENCES  1009
#define IDC_GUIDE        1010

#define WM_APP_PROGRESS  (WM_APP + 1)
#define WM_APP_CONFIRM   (WM_APP + 2)
#define WM_APP_DONE      (WM_APP + 3)

typedef struct AppWindow {
    HWND hwnd;
    HWND status;
    HWND progress;
    HWND result;
    HWND copy_button;
    HWND log_button;
    HWND close_button;
    HWND printer_combo;
    HWND queue_button;
    HWND preferences_button;
    HWND guide_button;
    HFONT font;
    HFONT title_font;
    HFONT result_font;
    HBRUSH white_brush;
    RepairContext *repair;
    HANDLE worker;
    int running;
    int finished;
    DWORD exit_code;
} AppWindow;

static AppWindow app;
static int elevated_user_differs;

static int elevated_user_is_different(void)
{
    DWORD session_id = 0;
    wchar_t *session_user = NULL;
    DWORD bytes = 0;
    wchar_t process_user[256] = {0};
    DWORD process_user_cch = sizeof(process_user) / sizeof(process_user[0]);
    int same = 0;

    if (!ProcessIdToSessionId(GetCurrentProcessId(), &session_id)) {
        return 1;
    }
    if (!WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE,
                                     session_id, WTSUserName,
                                     &session_user, &bytes)) {
        return 1;
    }
    if (!GetUserNameW(process_user, &process_user_cch)) {
        WTSFreeMemory(session_user);
        return 1;
    }
    if (session_user != NULL && session_user[0] != L'\0' &&
        _wcsicmp(session_user, process_user) == 0) {
        same = 1;
    }
    WTSFreeMemory(session_user);
    return same ? 0 : 1;
}

static DWORD WINAPI repair_worker(LPVOID parameter);

static void append_result_text(HWND edit, const wchar_t *text)
{
    int length = GetWindowTextLengthW(edit);
    SendMessageW(edit, EM_SETSEL, length, length);
    SendMessageW(edit, EM_REPLACESEL, FALSE, (LPARAM)text);
    SendMessageW(edit, EM_REPLACESEL, FALSE, (LPARAM)L"\r\n");
}

static void set_status(const wchar_t *text)
{
    SetWindowTextW(app.status, text);
}

static int selected_printer(wchar_t *name, size_t cch, int *shared)
{
    LRESULT index;
    if (name == NULL || cch == 0 || app.repair == NULL) {
        return 0;
    }
    index = SendMessageW(app.printer_combo, CB_GETCURSEL, 0, 0);
    if (index == CB_ERR || index < 0 || index >= app.repair->printer_count) {
        return 0;
    }
    wcsncpy(name, app.repair->printers[index].name, cch - 1);
    name[cch - 1] = L'\0';
    if (shared != NULL) {
        *shared = app.repair->printers[index].shared;
    }
    return 1;
}

static void open_printui(HWND hwnd, const wchar_t *action)
{
    wchar_t printer[REPAIR_PRINTER_CCH];
    wchar_t parameters[REPAIR_PATH_CCH + REPAIR_PRINTER_CCH * 2];
    int shared = 0;
    HINSTANCE result;

    if (!selected_printer(printer, REPAIR_PRINTER_CCH, &shared)) {
        MessageBoxW(hwnd, L"没有可选择的打印机。请先确认打印机已添加到本机，或把结果发给 IT。",
                    APP_WINDOW_TITLE, MB_ICONINFORMATION | MB_OK);
        return;
    }
    if (shared) {
        MessageBoxW(hwnd,
                   L"这是共享打印机。当前电脑上的队列和首选项可能只影响本机连接；"
                   L"卡纸、设备面板错误和主机共享队列需要在提供打印的电脑上处理。",
                   APP_WINDOW_TITLE, MB_ICONINFORMATION | MB_OK);
    }
    if (wcscmp(action, L"/e") == 0) {
        if (MessageBoxW(hwnd,
                        L"即将打开 Windows“打印首选项”。\n\n"
                        L"这里只能检查当前电脑的纸张、方向、双面等默认值，"
                        L"不会自动修改设置，也不会改变打印机面板或其他同事的配置。\n\n"
                        L"是否继续？",
                        L"打开打印首选项", MB_ICONINFORMATION | MB_OKCANCEL) != IDOK) {
            return;
        }
    }

    _snwprintf(parameters, sizeof(parameters) / sizeof(parameters[0]),
               L"printui.dll,PrintUIEntry %s /n \"%s\"", action, printer);
    parameters[sizeof(parameters) / sizeof(parameters[0]) - 1] = L'\0';
    result = ShellExecuteW(hwnd, L"open", L"rundll32.exe", parameters,
                           NULL, SW_SHOWNORMAL);
    if ((INT_PTR)result <= 32) {
        MessageBoxW(hwnd, L"无法打开 Windows 打印机页面。可以在“设备和打印机”中右键选择“查看正在打印的内容”或“打印首选项”。",
                    APP_WINDOW_TITLE, MB_ICONWARNING | MB_OK);
    }
}

static void show_device_guide(HWND hwnd)
{
    MessageBoxW(hwnd,
                L"打印机本体安全检查（不知道品牌型号时）：\n\n"
                L"1. 先看打印机面板上的文字、错误代码和闪烁图标，拍照留存。\n"
                L"2. 卡纸：按面板指示检查进纸口、出纸口、纸盒和双面单元；"
                L"不要强行抽纸或拆机。大型商用打印机的定影器可能高温，"
                L"请先关机并等待冷却。\n"
                L"3. 纸张：确认纸盒有纸、纸张没有受潮，纸张尺寸和导纸板匹配。\n"
                L"4. 机盖与耗材：确认检修门、墨粉盒/墨盒已正确安装。\n"
                L"5. 设置：在本机“打印首选项”中核对纸张大小、方向、双面和纸盒来源；"
                L"不要随意恢复出厂设置、清除网络或通讯录。\n"
                L"6. 共享打印机：请到 USB 连接的主机前检查面板和队列。\n"
                L"7. 如果 UAC 中使用了另一个管理员账号，可能看不到原用户的共享打印机连接；"
                L"请尽量使用原账号登录后运行，或把完整的 \\\\主机\\打印机 名称告诉 IT。\n\n"
                L"如果仍不能打印，请把结果和日志发给 IT，并附上打印机品牌型号、"
                L"面板错误代码及故障照片。程序无法代替人工取卡纸，也不会发送未知的厂商复位指令。",
                L"打印机本体处理指引", MB_ICONINFORMATION | MB_OK);
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT message,
                                     WPARAM wparam, LPARAM lparam)
{
    switch (message) {
    case WM_TIMER:
        if (wparam == 1 && app.running && app.worker == NULL) {
            KillTimer(hwnd, 1);
            app.worker = CreateThread(NULL, 0, repair_worker,
                                      app.repair, 0, NULL);
            if (app.worker == NULL) {
                app.running = 0;
                set_status(L"无法启动修复线程，请重新打开程序。");
                EnableWindow(app.close_button, TRUE);
            }
        }
        return 0;

    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wparam;
        SetBkMode(dc, TRANSPARENT);
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    }

    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wparam;
        SetBkColor(dc, RGB(255, 255, 255));
        SetTextColor(dc, RGB(35, 39, 42));
        return (LRESULT)app.white_brush;
    }

    case WM_APP_PROGRESS: {
        const wchar_t *text = (const wchar_t *)lparam;
        if (text != NULL) {
            append_result_text(app.result, text);
        }
        return 0;
    }

    case WM_APP_CONFIRM:
        return MessageBoxW(hwnd,
                           L"打印服务未能正常恢复，检测到后台打印队列文件。\n\n"
                           L"继续清理将取消本机尚未打印的任务，并删除卡住的 .SPL/.SHD 临时文件；"
                           L"打印机驱动、端口和配置不会被删除。\n\n"
                           L"如果有重要文档尚未重新打印，请先点“否”，联系 IT。\n\n"
                           L"现在是否清理这些打印任务？",
                           L"确认取消卡住的打印任务",
                           MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2);

    case WM_APP_DONE: {
        size_t summary_length = app.repair->summary ? wcslen(app.repair->summary) : 0;
        size_t final_cch = summary_length + REPAIR_PATH_CCH + 512;
        wchar_t *final_text = (wchar_t *)HeapAlloc(
            GetProcessHeap(), HEAP_ZERO_MEMORY, final_cch * sizeof(wchar_t));
        app.running = 0;
        app.finished = 1;
        app.exit_code = (DWORD)wparam;
        SendMessageW(app.progress, PBM_SETMARQUEE, FALSE, 0);
        ShowWindow(app.progress, SW_HIDE);
        EnableWindow(app.close_button, TRUE);
        EnableWindow(app.copy_button, TRUE);
        EnableWindow(app.log_button, app.repair->log_path[0] != L'\0');
        SendMessageW(app.printer_combo, CB_RESETCONTENT, 0, 0);
        for (int i = 0; i < app.repair->printer_count; ++i) {
            wchar_t label[REPAIR_PRINTER_CCH + REPAIR_PRINTER_CCH + 16];
            if (app.repair->printers[i].shared &&
                app.repair->printers[i].host[0] != L'\0') {
                _snwprintf(label, sizeof(label) / sizeof(label[0]),
                           L"%s  [共享主机: %s]", app.repair->printers[i].name,
                           app.repair->printers[i].host);
            } else {
                wcsncpy(label, app.repair->printers[i].name,
                        sizeof(label) / sizeof(label[0]) - 1);
                label[sizeof(label) / sizeof(label[0]) - 1] = L'\0';
            }
            label[sizeof(label) / sizeof(label[0]) - 1] = L'\0';
            SendMessageW(app.printer_combo, CB_ADDSTRING, 0, (LPARAM)label);
        }
        if (app.repair->printer_count > 0) {
            SendMessageW(app.printer_combo, CB_SETCURSEL, 0, 0);
        }
        EnableWindow(app.printer_combo, app.repair->printer_count > 0);
        EnableWindow(app.queue_button, app.repair->printer_count > 0);
        EnableWindow(app.preferences_button,
                     app.repair->printer_count > 0 && !elevated_user_differs);
        if (elevated_user_differs) {
            append_result_text(app.result,
                               L"提示：UAC 使用的管理员账号与当前登录用户不同，已禁用“检查打印首选项”，以免修改另一账号的默认设置。请使用原登录账号检查，或让 IT 远程协助。");
        }

        if (wparam == ERROR_SUCCESS) {
            set_status(L"修复完成：打印服务已恢复。请重新打印文档。");
        } else if (wparam == ERROR_ACCESS_DENIED) {
            set_status(L"未获得管理员权限，尚未执行修复。");
        } else {
            set_status(L"修复已结束，但仍有问题需要处理。请复制结果或把日志交给 IT。");
        }

        if (final_text != NULL) {
            if (summary_length > 0) {
                _snwprintf(final_text, final_cch - 1,
                           L"\r\n处理结果：\r\n%s", app.repair->summary);
                final_text[final_cch - 1] = L'\0';
                append_result_text(app.result, final_text);
            }
            if (app.repair->summary_truncated) {
                append_result_text(app.result,
                                   L"部分结果因内存不足未能显示，完整信息请查看日志。");
            }
            if (app.repair->log_path[0] != L'\0') {
                _snwprintf(final_text, final_cch - 1,
                           L"日志文件：%s", app.repair->log_path);
                final_text[final_cch - 1] = L'\0';
                append_result_text(app.result, final_text);
            }
            HeapFree(GetProcessHeap(), 0, final_text);
        } else {
            append_result_text(app.result,
                               L"结果文本内存分配失败，请直接查看日志文件。");
        }
        if (app.worker != NULL) {
            CloseHandle(app.worker);
            app.worker = NULL;
        }
        return 0;
    }

    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case IDC_COPY: {
            int length = GetWindowTextLengthW(app.result);
            HGLOBAL memory;
            wchar_t *destination;
            int copied = 0;
            if (!OpenClipboard(hwnd)) {
                MessageBoxW(hwnd, L"无法打开剪贴板，请直接选中结果文字复制。",
                            L"复制失败", MB_ICONINFORMATION | MB_OK);
                return 0;
            }
            EmptyClipboard();
            memory = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)(length + 1) * sizeof(wchar_t));
            if (memory != NULL) {
                destination = (wchar_t *)GlobalLock(memory);
                if (destination != NULL) {
                    GetWindowTextW(app.result, destination, length + 1);
                    GlobalUnlock(memory);
                    if (SetClipboardData(CF_UNICODETEXT, memory) != NULL) {
                        copied = 1;
                    } else {
                        GlobalFree(memory);
                    }
                } else {
                    GlobalFree(memory);
                }
            }
            CloseClipboard();
            if (copied) {
                set_status(L"结果已复制，可以粘贴到邮件或聊天窗口发给 IT。");
            } else {
                MessageBoxW(hwnd, L"复制失败，请直接选中结果文字复制。",
                            L"复制失败", MB_ICONINFORMATION | MB_OK);
            }
            return 0;
        }

        case IDC_LOG: {
            wchar_t parameters[REPAIR_PATH_CCH + 32];
            HINSTANCE result;
            if (app.repair->log_path[0] == L'\0') {
                return 0;
            }
            _snwprintf(parameters, sizeof(parameters) / sizeof(parameters[0]),
                       L"/select,\"%s\"", app.repair->log_path);
            result = ShellExecuteW(hwnd, L"open", L"explorer.exe", parameters,
                                   NULL, SW_SHOWNORMAL);
            if ((INT_PTR)result <= 32) {
                MessageBoxW(hwnd, app.repair->log_path,
                            L"日志位置（请手动打开）", MB_ICONINFORMATION | MB_OK);
            }
            return 0;
        }

        case IDC_QUEUE:
            if (!app.running) {
                open_printui(hwnd, L"/o");
            }
            return 0;

        case IDC_PREFERENCES:
            if (!app.running) {
                open_printui(hwnd, L"/e");
            }
            return 0;

        case IDC_GUIDE:
            show_device_guide(hwnd);
            return 0;

        case IDC_CLOSE:
            if (!app.running) {
                DestroyWindow(hwnd);
            }
            return 0;
        }
        return 0;

    case WM_CLOSE:
        if (app.running) {
            MessageBoxW(hwnd, L"修复仍在进行，请等待服务操作结束后再关闭。",
                        L"请稍候", MB_ICONINFORMATION | MB_OK);
            return 0;
        }
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;

    case WM_NCDESTROY:
        if (app.font != NULL) {
            DeleteObject(app.font);
        }
        if (app.title_font != NULL) {
            DeleteObject(app.title_font);
        }
        if (app.result_font != NULL) {
            DeleteObject(app.result_font);
        }
        if (app.white_brush != NULL) {
            DeleteObject(app.white_brush);
        }
        if (app.repair != NULL) {
            repair_summary_free(app.repair);
            HeapFree(GetProcessHeap(), 0, app.repair);
            app.repair = NULL;
        }
        return 0;
    }

    return DefWindowProcW(hwnd, message, wparam, lparam);
}

static DWORD WINAPI repair_worker(LPVOID parameter)
{
    RepairContext *context = (RepairContext *)parameter;
    DWORD result = repair_run(context);
    PostMessageW(app.hwnd, WM_APP_DONE, result, 0);
    return result;
}

static void progress_callback(const wchar_t *message, void *user_data)
{
    HWND hwnd = (HWND)user_data;
    SendMessageW(hwnd, WM_APP_PROGRESS, 0, (LPARAM)message);
}

static int confirm_callback(void *user_data)
{
    HWND hwnd = (HWND)user_data;
    return SendMessageW(hwnd, WM_APP_CONFIRM, 0, 0) == IDYES;
}

static HWND create_control(HWND parent, const wchar_t *class_name,
                           const wchar_t *text, DWORD style,
                           int x, int y, int width, int height, int id)
{
    HWND control = CreateWindowExW(0, class_name, text,
                                  WS_CHILD | WS_VISIBLE | style,
                                  x, y, width, height, parent,
                                  (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(control, WM_SETFONT, (WPARAM)app.font, TRUE);
    return control;
}

static void create_interface(HWND hwnd)
{
    HWND title;
    INITCOMMONCONTROLSEX common;

    app.font = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    app.title_font = CreateFontW(-24, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                 DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    app.result_font = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                   CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                   DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    app.white_brush = CreateSolidBrush(RGB(255, 255, 255));

    title = create_control(hwnd, L"STATIC", L"打印机连接修复",
                           SS_LEFT, 28, 22, 500, 36, 0);
    SendMessageW(title, WM_SETFONT, (WPARAM)app.title_font, TRUE);

    create_control(
        hwnd, L"STATIC",
        L"将检查并重启打印后台服务；不会删除打印机、驱动或网络配置。",
        SS_LEFT, 28, 62, 650, 26, 0);

    app.status = create_control(hwnd, L"STATIC", L"正在准备...",
                                SS_LEFT, 28, 98, 650, 26, IDC_STATUS);

    common.dwSize = sizeof(common);
    common.dwICC = ICC_PROGRESS_CLASS;
    InitCommonControlsEx(&common);
    app.progress = CreateWindowExW(0, PROGRESS_CLASSW, NULL,
                                   WS_CHILD | WS_VISIBLE | PBS_MARQUEE,
                                   28, 128, 656, 12, hwnd,
                                   (HMENU)(INT_PTR)IDC_PROGRESS,
                                   GetModuleHandleW(NULL), NULL);
    SendMessageW(app.progress, PBM_SETMARQUEE, TRUE, 40);

    app.result = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY |
            ES_AUTOVSCROLL | ES_WANTRETURN,
        28, 154, 656, 276, hwnd, (HMENU)(INT_PTR)IDC_RESULT,
        GetModuleHandleW(NULL), NULL);
    SendMessageW(app.result, WM_SETFONT, (WPARAM)app.result_font, TRUE);
    SendMessageW(app.result, EM_SETLIMITTEXT, 120000, 0);

    create_control(hwnd, L"STATIC", L"选择打印机：",
                   SS_LEFT, 28, 445, 104, 26, 0);
    app.printer_combo = CreateWindowExW(
        0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
        132, 441, 552, 180, hwnd, (HMENU)(INT_PTR)IDC_PRINTERS,
        GetModuleHandleW(NULL), NULL);
    SendMessageW(app.printer_combo, WM_SETFONT, (WPARAM)app.font, TRUE);

    app.queue_button = create_control(hwnd, L"BUTTON", L"打开打印队列",
                                      BS_PUSHBUTTON | WS_TABSTOP,
                                      28, 482, 136, 36, IDC_QUEUE);
    app.preferences_button = create_control(hwnd, L"BUTTON", L"检查打印首选项",
                                            BS_PUSHBUTTON | WS_TABSTOP,
                                            174, 482, 160, 36, IDC_PREFERENCES);
    app.guide_button = create_control(hwnd, L"BUTTON", L"设备处理指引",
                                       BS_PUSHBUTTON | WS_TABSTOP,
                                       344, 482, 146, 36, IDC_GUIDE);
    app.copy_button = create_control(hwnd, L"BUTTON", L"复制结果",
                                     BS_PUSHBUTTON | WS_TABSTOP,
                                     28, 526, 112, 36, IDC_COPY);
    app.log_button = create_control(hwnd, L"BUTTON", L"打开日志位置",
                                    BS_PUSHBUTTON | WS_TABSTOP,
                                    150, 526, 136, 36, IDC_LOG);
    app.close_button = create_control(hwnd, L"BUTTON", L"关闭",
                                      BS_PUSHBUTTON | WS_TABSTOP,
                                      572, 526, 112, 36, IDC_CLOSE);
    EnableWindow(app.copy_button, FALSE);
    EnableWindow(app.log_button, FALSE);
    EnableWindow(app.printer_combo, FALSE);
    EnableWindow(app.queue_button, FALSE);
    EnableWindow(app.preferences_button, FALSE);

    SendMessageW(hwnd, WM_SETICON, ICON_BIG,
                 (LPARAM)LoadIconW(NULL, IDI_APPLICATION));
    SendMessageW(hwnd, WM_SETICON, ICON_SMALL,
                 (LPARAM)LoadIconW(NULL, IDI_APPLICATION));
}

static BOOL elevate_if_needed(void)
{
    HANDLE token;
    TOKEN_ELEVATION elevation;
    DWORD size = sizeof(elevation);

    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        BOOL elevated = FALSE;
        if (GetTokenInformation(token, TokenElevation, &elevation,
                                sizeof(elevation), &size)) {
            elevated = elevation.TokenIsElevated;
        }
        CloseHandle(token);
        if (elevated || repair_services_manageable()) {
            return TRUE;
        }
    }

    {
        wchar_t path[REPAIR_PATH_CCH];
        SHELLEXECUTEINFOW info;
        DWORD length = GetModuleFileNameW(NULL, path, REPAIR_PATH_CCH);
        if (length == 0 || length >= REPAIR_PATH_CCH) {
            MessageBoxW(NULL, L"无法获取程序位置，请把程序放在较短的路径后重试。",
                        APP_WINDOW_TITLE, MB_ICONERROR | MB_OK);
            return FALSE;
        }

        ZeroMemory(&info, sizeof(info));
        info.cbSize = sizeof(info);
        info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
        info.lpVerb = L"runas";
        info.lpFile = path;
        info.lpParameters = L"--printer";
        info.nShow = SW_SHOWNORMAL;

        if (!ShellExecuteExW(&info)) {
            DWORD error = GetLastError();
            if (error != ERROR_CANCELLED) {
                wchar_t message[512];
                _snwprintf(message, 512,
                           L"无法请求管理员权限（错误码 %lu）。\r\n\r\n"
                           L"请右键单击本程序，选择“以管理员身份运行”；或联系 IT 将你的账号加入可管理打印服务的组。",
                           error);
                MessageBoxW(NULL, message, APP_WINDOW_TITLE,
                            MB_ICONWARNING | MB_OK);
            } else {
                MessageBoxW(NULL,
                           L"修复需要管理员权限。你可以重新双击并在权限窗口点击“是”，"
                           L"或右键选择“以管理员身份运行”。\r\n\r\n程序未修改任何设置。",
                           APP_WINDOW_TITLE, MB_ICONINFORMATION | MB_OK);
            }
            if (info.hProcess != NULL) {
                CloseHandle(info.hProcess);
            }
            return FALSE;
        }
        if (info.hProcess != NULL) {
            CloseHandle(info.hProcess);
        }
    }
    return FALSE;
}

int printer_app_main(HINSTANCE instance, int show_command)
{
    WNDCLASSEXW wc;
    HWND existing;
    MSG message;
    RECT desktop;
    int width = 728;
    int height = 620;
    int x;
    int y;
    HANDLE mutex;

    if (!elevate_if_needed()) {
        return 0;
    }

    mutex = CreateMutexW(NULL, FALSE, L"Local\\CompanyPrinterRepair_v1");
    if (mutex != NULL && GetLastError() == ERROR_ALREADY_EXISTS) {
        existing = FindWindowW(APP_WINDOW_CLASS, APP_WINDOW_TITLE);
        if (existing != NULL) {
            ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
        }
        CloseHandle(mutex);
        return 0;
    }

    ZeroMemory(&app, sizeof(app));
    app.repair = (RepairContext *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY,
                                           sizeof(RepairContext));
    if (app.repair == NULL) {
        MessageBoxW(NULL, L"内存不足，程序无法启动。", APP_WINDOW_TITLE,
                    MB_ICONERROR | MB_OK);
        return 1;
    }
    repair_context_init(app.repair);
    elevated_user_differs = elevated_user_is_different();

    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = APP_WINDOW_CLASS;
    RegisterClassExW(&wc);

    SystemParametersInfoW(SPI_GETWORKAREA, 0, &desktop, 0);
    x = (desktop.right - desktop.left - width) / 2;
    y = (desktop.bottom - desktop.top - height) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;

    app.hwnd = CreateWindowExW(0, APP_WINDOW_CLASS, APP_WINDOW_TITLE,
                               WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU |
                                   WS_MINIMIZEBOX,
                               x, y, width, height, NULL, NULL, instance, NULL);
    if (app.hwnd == NULL) {
        return 1;
    }

    create_interface(app.hwnd);
    ShowWindow(app.hwnd, show_command);
    UpdateWindow(app.hwnd);

    app.running = 1;
    app.repair->user_data = app.hwnd;
    app.repair->progress = progress_callback;
    app.repair->confirm_queue_clear = confirm_callback;
    if (SetTimer(app.hwnd, 1, 80, NULL) == 0) {
        app.running = 0;
        EnableWindow(app.close_button, TRUE);
        set_status(L"无法启动修复任务，请关闭程序后重新双击。");
        MessageBoxW(app.hwnd, L"系统资源不足，修复任务未能启动。请重新打开程序或联系 IT。",
                    APP_WINDOW_TITLE, MB_ICONERROR | MB_OK);
    }

    while (GetMessageW(&message, NULL, 0, 0)) {
        if (message.message == WM_QUIT) {
            break;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    if (mutex != NULL) {
        CloseHandle(mutex);
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous,
                    PWSTR command_line, int show_command)
{
    int argc;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    int result;
    UNREFERENCED_PARAMETER(previous);

    if (argv != NULL && argc >= 2 && wcscmp(argv[1], L"--printer") == 0) {
        LocalFree(argv);
        return printer_app_main(instance, show_command);
    }
    if (argv != NULL && argc >= 5 && wcscmp(argv[1], L"--net-helper") == 0) {
        ULONG index = (ULONG)wcstoul(argv[3], NULL, 10);
        result = network_helper_main(argv[2], index, argv[4]);
        LocalFree(argv);
        return result;
    }
    if (argv != NULL) LocalFree(argv);
    (void)command_line;
    return toolbox_home_show(instance, show_command);
}
