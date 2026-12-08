#ifndef PLUTON_FILEUTIL_H
#define PLUTON_FILEUTIL_H

#include "core/Common.h"

namespace PLUTON_Player
{
    class FileUtil
    {
    public:
        static std::wstring Combine(const std::wstring& left, const std::wstring& right);
        static std::wstring GetParent(const std::wstring& path);
        static bool FileExists(const std::wstring& path);
        static bool DirectoryExists(const std::wstring& path);
        static bool CreateDirectories(const std::wstring& path);
        static bool DeleteFileIfExists(const std::wstring& path);
        static bool DeleteDirectory(const std::wstring& path);
        static std::wstring GetExecutablePath();
        static std::wstring GetErrorMessage(DWORD errorCode);

        static std::wstring GetRootDirectory();
        static std::wstring GetClientsDirectory();
        static std::wstring GetTempDirectory();
        static std::wstring GetLogFilePath();
    };
}

#endif
