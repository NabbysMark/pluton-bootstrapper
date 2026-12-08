#ifndef PLUTON_HTTP_H
#define PLUTON_HTTP_H

#include "core/Common.h"

namespace PLUTON_Player
{
    class Http
    {
    public:
        static bool DownloadString(const std::wstring& url, std::string& body, std::wstring& error);
        static bool DownloadFile(const std::wstring& url, const std::wstring& path, ProgressCallback progress, void* context, std::wstring& error);
    private:
        static bool Download(const std::wstring& url, HANDLE file, std::string* body, ProgressCallback progress, void* context, std::wstring& error);
        static bool DownloadOnce(const std::wstring& url, HANDLE file, std::string* body, ProgressCallback progress, void* context, std::wstring& error, DWORD& winInetError);
    };
}

#endif
