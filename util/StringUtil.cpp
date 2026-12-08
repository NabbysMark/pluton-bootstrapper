#include "util/StringUtil.h"
#include <stdarg.h>
#include <stdio.h>

namespace PLUTON_Player
{
    std::wstring StringUtil::Format(const wchar_t* format, ...)
    {
        std::vector<wchar_t> buffer(512);
        for (;;)
        {
            va_list args;
            va_start(args, format);
            int written = _vsnwprintf(&buffer[0], buffer.size() - 1, format, args);
            va_end(args);

            if (written >= 0 && (size_t)written < buffer.size() - 1)
            {
                return std::wstring(&buffer[0], written);
            }
            if (buffer.size() >= (1 << 20))
            {
                buffer[buffer.size() - 1] = 0;
                return std::wstring(&buffer[0]);
            }
            buffer.resize(buffer.size() * 2);
        }
    }

    std::string StringUtil::ToUtf8(const std::wstring& text)
    {
        if (text.empty())
        {
            return std::string();
        }
        int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), NULL, 0, NULL, NULL);
        if (size <= 0)
        {
            return std::string();
        }
        std::string result(size, '\0');
        WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), &result[0], size, NULL, NULL);
        return result;
    }

    std::wstring StringUtil::FromCodePage(const char* data, size_t length, UINT codePage)
    {
        if (length == 0)
        {
            return std::wstring();
        }
        int size = MultiByteToWideChar(codePage, 0, data, (int)length, NULL, 0);
        if (size <= 0)
        {
            return std::wstring();
        }
        std::wstring result(size, L'\0');
        MultiByteToWideChar(codePage, 0, data, (int)length, &result[0], size);
        return result;
    }

    std::wstring StringUtil::FromUtf8(const std::string& text)
    {
        return FromCodePage(text.data(), text.size(), CP_UTF8);
    }

    std::wstring StringUtil::ToLower(const std::wstring& text)
    {
        std::wstring result = text;
        if (!result.empty())
        {
            CharLowerBuffW(&result[0], (DWORD)result.size());
        }
        return result;
    }

    std::wstring StringUtil::Trim(const std::wstring& text)
    {
        const wchar_t* whitespace = L" \t\r\n\xFEFF";
        size_t start = text.find_first_not_of(whitespace);
        if (start == std::wstring::npos)
        {
            return std::wstring();
        }
        size_t end = text.find_last_not_of(whitespace);
        return text.substr(start, end - start + 1);
    }

    bool StringUtil::StartsWithNoCase(const std::wstring& text, const std::wstring& prefix)
    {
        if (text.size() < prefix.size())
        {
            return false;
        }
        return ToLower(text.substr(0, prefix.size())) == ToLower(prefix);
    }

    std::wstring StringUtil::UrlEncode(const std::wstring& text)
    {
        static const char hex[] = "0123456789ABCDEF";
        std::string bytes = ToUtf8(text);
        std::wstring result;
        for (size_t i = 0; i < bytes.size(); i++)
        {
            unsigned char c = (unsigned char)bytes[i];
            bool unreserved = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
            if (unreserved)
            {
                result += (wchar_t)c;
            }
            else
            {
                result += L'%';
                result += (wchar_t)hex[c >> 4];
                result += (wchar_t)hex[c & 15];
            }
        }
        return result;
    }

    static int HexValue(wchar_t c)
    {
        if (c >= L'0' && c <= L'9') return c - L'0';
        if (c >= L'a' && c <= L'f') return c - L'a' + 10;
        if (c >= L'A' && c <= L'F') return c - L'A' + 10;
        return -1;
    }

    std::wstring StringUtil::UrlDecode(const std::wstring& text)
    {
        std::string bytes;
        for (size_t i = 0; i < text.size(); i++)
        {
            wchar_t c = text[i];
            if (c == L'+')
            {
                bytes += ' ';
            }
            else if (c == L'%' && i + 2 < text.size() && HexValue(text[i + 1]) >= 0 && HexValue(text[i + 2]) >= 0)
            {
                bytes += (char)(HexValue(text[i + 1]) * 16 + HexValue(text[i + 2]));
                i += 2;
            }
            else if (c < 0x80)
            {
                bytes += (char)c;
            }
            else
            {
                bytes += ToUtf8(std::wstring(1, c));
            }
        }
        return FromUtf8(bytes);
    }

    std::wstring StringUtil::FormatBytes(ULONGLONG bytes)
    {
        if (bytes < 1024 * 1024)
        {
            return Format(L"%.0f KB", (double)bytes / 1024.0);
        }
        return Format(L"%.1f MB", (double)bytes / (1024.0 * 1024.0));
    }
}
