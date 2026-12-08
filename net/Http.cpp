#include "net/Http.h"
#include "core/Config.h"
#include "util/Console.h"
#include "util/FileUtil.h"
#include "util/StringUtil.h"
#include <wininet.h>

namespace PLUTON_Player
{
    static const DWORD kOptionSecureProtocols = 151;
    static const DWORD kProtocolTls10 = 0x00000080;
    static const DWORD kProtocolTls11 = 0x00000200;
    static const DWORD kProtocolTls12 = 0x00000800;

    static bool IsSecureChannelFailure(DWORD error)
    {
        switch (error)
        {
        case 12029:
        case 12030:
        case 12031:
        case 12037:
        case 12038:
        case 12044:
        case 12045:
        case 12055:
        case 12057:
        case 12157:
        case 12169:
        case 12175:
            return true;
        default:
            return false;
        }
    }

    bool Http::DownloadString(const std::wstring& url, std::string& body, std::wstring& error)
    {
        body.clear();
        return Download(url, INVALID_HANDLE_VALUE, &body, NULL, NULL, error);
    }

    bool Http::DownloadFile(const std::wstring& url, const std::wstring& path, ProgressCallback progress, void* context, std::wstring& error)
    {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file == INVALID_HANDLE_VALUE)
        {
            error = L"Cannot create " + path + L": " + FileUtil::GetErrorMessage(GetLastError());
            return false;
        }
        bool success = Download(url, file, NULL, progress, context, error);
        CloseHandle(file);
        if (!success)
        {
            FileUtil::DeleteFileIfExists(path);
        }
        return success;
    }

    bool Http::Download(const std::wstring& url, HANDLE file, std::string* body, ProgressCallback progress, void* context, std::wstring& error)
    {
        DWORD winInetError = 0;
        if (DownloadOnce(url, file, body, progress, context, error, winInetError))
        {
            return true;
        }

        if (Config::AllowHttpFallback() && StringUtil::StartsWithNoCase(url, L"https://") && IsSecureChannelFailure(winInetError))
        {
            std::wstring httpUrl = L"http://" + url.substr(8);
            Console::WriteLine(L"HTTPS failed (" + error + L"), retrying over HTTP: " + httpUrl);

            if (file != INVALID_HANDLE_VALUE)
            {
                SetFilePointer(file, 0, NULL, FILE_BEGIN);
                SetEndOfFile(file);
            }
            if (body != NULL)
            {
                body->clear();
            }
            return DownloadOnce(httpUrl, file, body, progress, context, error, winInetError);
        }
        return false;
    }

    bool Http::DownloadOnce(const std::wstring& url, HANDLE file, std::string* body, ProgressCallback progress, void* context, std::wstring& error, DWORD& winInetError)
    {
        winInetError = 0;
        HINTERNET session = InternetOpenW(Config::UserAgent(), INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
        if (session == NULL)
        {
            winInetError = GetLastError();
            error = L"InternetOpen failed: " + FileUtil::GetErrorMessage(winInetError);
            return false;
        }

        DWORD protocols = kProtocolTls10 | kProtocolTls11 | kProtocolTls12;
        InternetSetOptionW(session, kOptionSecureProtocols, &protocols, sizeof(protocols));

        DWORD timeout = 30000;
        InternetSetOptionW(session, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
        InternetSetOptionW(session, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));
        InternetSetOptionW(session, INTERNET_OPTION_SEND_TIMEOUT, &timeout, sizeof(timeout));

        DWORD flags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_PRAGMA_NOCACHE | INTERNET_FLAG_NO_UI | INTERNET_FLAG_NO_COOKIES | INTERNET_FLAG_KEEP_CONNECTION;
        FILETIME now;
        GetSystemTimeAsFileTime(&now);
        std::wstring requestUrl = url + (url.find(L'?') == std::wstring::npos ? L"?" : L"&") + StringUtil::Format(L"nocache=%08lx%08lx%lx", now.dwHighDateTime, now.dwLowDateTime, GetCurrentProcessId());
        const wchar_t* headers = L"Cache-Control: no-cache, no-store, max-age=0\r\nPragma: no-cache\r\n";
        HINTERNET request = InternetOpenUrlW(session, requestUrl.c_str(), headers, (DWORD)-1, flags, 0);
        if (request == NULL)
        {
            winInetError = GetLastError();
            error = L"Cannot connect to " + url + L": " + FileUtil::GetErrorMessage(winInetError);
            InternetCloseHandle(session);
            return false;
        }

        bool success = false;
        DWORD statusCode = 0;
        DWORD size = sizeof(statusCode);
        if (HttpQueryInfoW(request, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &statusCode, &size, NULL) && statusCode != 200)
        {
            error = StringUtil::Format(L"%ls returned HTTP %lu", url.c_str(), statusCode);
        }
        else
        {
            ULONGLONG total = 0;
            wchar_t lengthText[32];
            size = sizeof(lengthText);
            if (HttpQueryInfoW(request, HTTP_QUERY_CONTENT_LENGTH, lengthText, &size, NULL))
            {
                total = _wcstoui64(lengthText, NULL, 10);
            }

            std::vector<char> buffer(64 * 1024);
            ULONGLONG received = 0;
            success = true;
            if (progress != NULL && !progress(context, 0, total))
            {
                error = L"Cancelled by user.";
                success = false;
            }

            while (success)
            {
                DWORD read = 0;
                if (!InternetReadFile(request, &buffer[0], (DWORD)buffer.size(), &read))
                {
                    winInetError = GetLastError();
                    error = L"Download of " + url + L" failed: " + FileUtil::GetErrorMessage(winInetError);
                    success = false;
                    break;
                }
                if (read == 0)
                {
                    break;
                }

                if (body != NULL)
                {
                    body->append(&buffer[0], read);
                }
                if (file != INVALID_HANDLE_VALUE)
                {
                    DWORD written = 0;
                    if (!WriteFile(file, &buffer[0], read, &written, NULL) || written != read)
                    {
                        error = L"Cannot write downloaded data: " + FileUtil::GetErrorMessage(GetLastError());
                        success = false;
                        break;
                    }
                }

                received += read;
                if (progress != NULL && !progress(context, received, total))
                {
                    error = L"Cancelled by user.";
                    success = false;
                    break;
                }
            }

            if (success && total != 0 && received != total)
            {
                error = StringUtil::Format(L"Download of %ls was incomplete (%I64u of %I64u bytes).", url.c_str(), received, total);
                success = false;
            }
        }

        InternetCloseHandle(request);
        InternetCloseHandle(session);
        return success;
    }
}
