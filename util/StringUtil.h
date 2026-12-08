#ifndef PLUTON_STRINGUTIL_H
#define PLUTON_STRINGUTIL_H

#include "core/Common.h"

namespace PLUTON_Player
{
    class StringUtil
    {
    public:
        static std::wstring Format(const wchar_t* format, ...);
        static std::string ToUtf8(const std::wstring& text);
        static std::wstring FromUtf8(const std::string& text);
        static std::wstring FromCodePage(const char* data, size_t length, UINT codePage);
        static std::wstring ToLower(const std::wstring& text);
        static std::wstring Trim(const std::wstring& text);
        static bool StartsWithNoCase(const std::wstring& text, const std::wstring& prefix);
        static std::wstring UrlEncode(const std::wstring& text);
        static std::wstring UrlDecode(const std::wstring& text);
        static std::wstring FormatBytes(ULONGLONG bytes);
    };
}

#endif
