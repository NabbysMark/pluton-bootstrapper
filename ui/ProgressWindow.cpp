#include "ui/ProgressWindow.h"
#include "core/Resource.h"
#include <commctrl.h>

#ifndef PBS_MARQUEE
#define PBS_MARQUEE 0x08
#endif
#ifndef PBM_SETMARQUEE
#define PBM_SETMARQUEE (WM_USER + 10)
#endif

namespace PLUTON_Player
{
    static const UINT WM_PW_STATUS = WM_APP + 1;
    static const UINT WM_PW_DETAIL = WM_APP + 2;
    static const UINT WM_PW_PROGRESS = WM_APP + 3;
    static const UINT WM_PW_CLOSE = WM_APP + 4;

    static HWND s_window = NULL;
    static HWND s_status = NULL;
    static HWND s_detail = NULL;
    static HWND s_progress = NULL;
    static HFONT s_font = NULL;
    static HFONT s_boldFont = NULL;
    static volatile LONG s_cancelled = 0;
    static volatile LONG s_lastPermille = -2;
    static bool s_marquee = false;

    static void SetMarquee(bool enable)
    {
        if (enable == s_marquee)
        {
            return;
        }
        s_marquee = enable;
        LONG_PTR style = GetWindowLongPtrW(s_progress, GWL_STYLE);
        if (enable)
        {
            SetWindowLongPtrW(s_progress, GWL_STYLE, style | PBS_MARQUEE);
            SendMessageW(s_progress, PBM_SETMARQUEE, TRUE, 30);
        }
        else
        {
            SendMessageW(s_progress, PBM_SETMARQUEE, FALSE, 0);
            SetWindowLongPtrW(s_progress, GWL_STYLE, style & ~(LONG_PTR)PBS_MARQUEE);
        }
    }

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_PW_STATUS:
        case WM_PW_DETAIL:
            {
                std::wstring* text = (std::wstring*)lParam;
                SetWindowTextW(message == WM_PW_STATUS ? s_status : s_detail, text->c_str());
                delete text;
                return 0;
            }
        case WM_PW_PROGRESS:
            {
                int permille = (int)wParam;
                if (permille < 0)
                {
                    SetMarquee(true);
                }
                else
                {
                    SetMarquee(false);
                    SendMessageW(s_progress, PBM_SETPOS, permille, 0);
                }
                return 0;
            }
        case WM_PW_CLOSE:
            DestroyWindow(window);
            return 0;
        case WM_CLOSE:
            if (s_cancelled == 0 && MessageBoxW(window, L"Do you want to cancel?", L"PLUTON Player", MB_YESNO | MB_ICONQUESTION) == IDYES)
            {
                InterlockedExchange(&s_cancelled, 1);
                SetWindowTextW(s_status, L"Cancelling...");
            }
            return 0;
        case WM_CTLCOLORSTATIC:
            SetBkMode((HDC)wParam, TRANSPARENT);
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        case WM_DESTROY:
            s_window = NULL;
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    bool ProgressWindow::Create(HINSTANCE instance, const std::wstring& title)
    {
        INITCOMMONCONTROLSEX controls;
        controls.dwSize = sizeof(controls);
        controls.dwICC = ICC_PROGRESS_CLASS;
        InitCommonControlsEx(&controls);

        WNDCLASSEXW windowClass;
        ZeroMemory(&windowClass, sizeof(windowClass));
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = WindowProc;
        windowClass.hInstance = instance;
        windowClass.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APPICON));
        windowClass.hIconSm = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
        windowClass.hCursor = LoadCursor(NULL, IDC_ARROW);
        windowClass.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        windowClass.lpszClassName = L"PlutonPlayerProgress";
        if (!RegisterClassExW(&windowClass))
        {
            return false;
        }

        NONCLIENTMETRICSW metrics;
        ZeroMemory(&metrics, sizeof(metrics));
        metrics.cbSize = sizeof(metrics);
        if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0))
        {
            s_font = CreateFontIndirectW(&metrics.lfMessageFont);
            metrics.lfMessageFont.lfWeight = FW_BOLD;
            s_boldFont = CreateFontIndirectW(&metrics.lfMessageFont);
        }
        if (s_font == NULL)
        {
            s_font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
            s_boldFont = s_font;
        }

        const int clientWidth = 420;
        const int clientHeight = 104;
        DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
        RECT rect = { 0, 0, clientWidth, clientHeight };
        AdjustWindowRect(&rect, style, FALSE);
        int width = rect.right - rect.left;
        int height = rect.bottom - rect.top;

        RECT workArea;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
        int x = workArea.left + ((workArea.right - workArea.left) - width) / 2;
        int y = workArea.top + ((workArea.bottom - workArea.top) - height) / 2;

        s_window = CreateWindowExW(0, windowClass.lpszClassName, title.c_str(), style, x, y, width, height, NULL, NULL, instance, NULL);
        if (s_window == NULL)
        {
            return false;
        }

        s_status = CreateWindowExW(0, L"STATIC", L"Starting...", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS, 16, 14, clientWidth - 32, 20, s_window, NULL, instance, NULL);
        s_progress = CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE, 16, 42, clientWidth - 32, 20, s_window, NULL, instance, NULL);
        s_detail = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_ENDELLIPSIS, 16, 72, clientWidth - 32, 20, s_window, NULL, instance, NULL);

        SendMessageW(s_status, WM_SETFONT, (WPARAM)s_boldFont, TRUE);
        SendMessageW(s_detail, WM_SETFONT, (WPARAM)s_font, TRUE);
        SendMessageW(s_progress, PBM_SETRANGE32, 0, 1000);

        ShowWindow(s_window, SW_SHOWNORMAL);
        UpdateWindow(s_window);
        SetForegroundWindow(s_window);
        return true;
    }

    void ProgressWindow::RunMessageLoop()
    {
        MSG message;
        while (GetMessageW(&message, NULL, 0, 0) > 0)
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }

    static void PostText(UINT message, const std::wstring& text)
    {
        HWND window = s_window;
        if (window == NULL)
        {
            return;
        }
        std::wstring* copy = new std::wstring(text);
        if (!PostMessageW(window, message, 0, (LPARAM)copy))
        {
            delete copy;
        }
    }

    void ProgressWindow::SetStatus(const std::wstring& text)
    {
        PostText(WM_PW_STATUS, text);
    }

    void ProgressWindow::SetDetail(const std::wstring& text)
    {
        PostText(WM_PW_DETAIL, text);
    }

    void ProgressWindow::SetProgress(ULONGLONG done, ULONGLONG total)
    {
        LONG permille = -1;
        if (total > 0)
        {
            permille = (LONG)((done >= total ? total : done) * 1000 / total);
        }
        if (InterlockedExchange(&s_lastPermille, permille) != permille)
        {
            HWND window = s_window;
            if (window != NULL)
            {
                PostMessageW(window, WM_PW_PROGRESS, (WPARAM)permille, 0);
            }
        }
    }

    void ProgressWindow::Close()
    {
        HWND window = s_window;
        if (window != NULL)
        {
            PostMessageW(window, WM_PW_CLOSE, 0, 0);
        }
    }

    bool ProgressWindow::IsCancelled()
    {
        return s_cancelled != 0;
    }

    HWND ProgressWindow::Handle()
    {
        return s_window;
    }
}
