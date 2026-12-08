#include "util/Console.h"
#include "util/StringUtil.h"

namespace PLUTON_Player
{
    static CRITICAL_SECTION s_lock;
    static bool s_initialized = false;
    static HANDLE s_consoleOut = NULL;
    static std::wstring s_logFilePath;

    void Console::Initialize(const std::wstring& logFilePath)
    {
        if (!s_initialized)
        {
            InitializeCriticalSection(&s_lock);
            s_initialized = true;
        }
        s_logFilePath = logFilePath;

        if (AttachConsole(ATTACH_PARENT_PROCESS))
        {
            s_consoleOut = GetStdHandle(STD_OUTPUT_HANDLE);
        }
    }

    void Console::WriteLine(const std::wstring& text)
    {
        SYSTEMTIME now;
        GetLocalTime(&now);
        std::wstring line = StringUtil::Format(L"[%04d-%02d-%02d %02d:%02d:%02d] ", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond) + text + L"\r\n";

        if (s_initialized)
        {
            EnterCriticalSection(&s_lock);
        }

        OutputDebugStringW(line.c_str());

        if (s_consoleOut != NULL && s_consoleOut != INVALID_HANDLE_VALUE)
        {
            DWORD written = 0;
            if (!WriteConsoleW(s_consoleOut, line.c_str(), (DWORD)line.size(), &written, NULL))
            {
                std::string utf8 = StringUtil::ToUtf8(line);
                WriteFile(s_consoleOut, utf8.c_str(), (DWORD)utf8.size(), &written, NULL);
            }
        }

        if (!s_logFilePath.empty())
        {
            HANDLE file = CreateFileW(s_logFilePath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
            if (file != INVALID_HANDLE_VALUE)
            {
                std::string utf8 = StringUtil::ToUtf8(line);
                DWORD written = 0;
                SetFilePointer(file, 0, NULL, FILE_END);
                WriteFile(file, utf8.c_str(), (DWORD)utf8.size(), &written, NULL);
                CloseHandle(file);
            }
        }

        if (s_initialized)
        {
            LeaveCriticalSection(&s_lock);
        }
    }
}
