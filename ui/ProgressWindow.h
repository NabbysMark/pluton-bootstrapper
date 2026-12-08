#ifndef PLUTON_PROGRESSWINDOW_H
#define PLUTON_PROGRESSWINDOW_H

#include "core/Common.h"

namespace PLUTON_Player
{
    class ProgressWindow
    {
    public:
        static bool Create(HINSTANCE instance, const std::wstring& title);
        static void RunMessageLoop();
        static void SetStatus(const std::wstring& text);
        static void SetDetail(const std::wstring& text);
        static void SetProgress(ULONGLONG done, ULONGLONG total);
        static void Close();
        static bool IsCancelled();
        static HWND Handle();
    };
}

#endif
