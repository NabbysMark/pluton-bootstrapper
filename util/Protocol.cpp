#include "util/Protocol.h"
#include "core/Config.h"
#include "util/FileUtil.h"
#include "util/StringUtil.h"

// magic

namespace PLUTON_Player
{
    std::wstring ProtocolRequest::Get(const std::wstring& key) const
    {
        std::map<std::wstring, std::wstring>::const_iterator it = parameters.find(StringUtil::ToLower(key));
        if (it == parameters.end())
        {
            return std::wstring();
        }
        return it->second;
    }

    bool ProtocolRequest::Has(const std::wstring& key) const
    {
        return parameters.find(StringUtil::ToLower(key)) != parameters.end();
    }

    static bool SetRegistryString(const std::wstring& subKey, const wchar_t* name, const std::wstring& value, std::wstring& error)
    {
        HKEY key = NULL;
        LONG result = RegCreateKeyExW(HKEY_CURRENT_USER, subKey.c_str(), 0, NULL, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, NULL, &key, NULL);
        if (result != ERROR_SUCCESS)
        {
            error = L"Cannot create HKCU\\" + subKey + L": " + FileUtil::GetErrorMessage((DWORD)result);
            return false;
        }
        result = RegSetValueExW(key, name, 0, REG_SZ, (const BYTE*)value.c_str(), (DWORD)((value.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(key);
        if (result != ERROR_SUCCESS)
        {
            error = L"Cannot write HKCU\\" + subKey + L": " + FileUtil::GetErrorMessage((DWORD)result);
            return false;
        }
        return true;
    }

    bool Protocol::Register(std::wstring& error)
    {
        std::wstring executable = FileUtil::GetExecutablePath();
        if (executable.empty())
        {
            error = L"Cannot determine the launcher's path.";
            return false;
        }

        std::wstring root = std::wstring(L"Software\\Classes\\") + Config::ProtocolName();
        return SetRegistryString(root, NULL, L"URL:PLUTON Player Protocol", error) && SetRegistryString(root, L"URL Protocol", L"", error) && SetRegistryString(root + L"\\DefaultIcon", NULL, L"\"" + executable + L"\",0", error) && SetRegistryString(root + L"\\shell\\open\\command", NULL, L"\"" + executable + L"\" \"%1\"", error);
    }

    bool Protocol::IsProtocolUrl(const std::wstring& argument)
    {
        return StringUtil::StartsWithNoCase(argument, std::wstring(Config::ProtocolName()) + L":");
    }

    bool Protocol::Parse(const std::wstring& url, ProtocolRequest& request, std::wstring& error)
    {
        request.action.clear();
        request.parameters.clear();

        if (!IsProtocolUrl(url))
        {
            error = L"Not a " + std::wstring(Config::ProtocolName()) + L":// URL: " + url;
            return false;
        }

        std::wstring rest = url.substr(wcslen(Config::ProtocolName()) + 1);
        while (!rest.empty() && rest[0] == L'/')
        {
            rest.erase(0, 1);
        }
        size_t hash = rest.find(L'#');
        if (hash != std::wstring::npos)
        {
            rest.erase(hash);
        }

        std::wstring query;
        size_t question = rest.find(L'?');
        if (question != std::wstring::npos)
        {
            query = rest.substr(question + 1);
            rest.erase(question);
        }
        while (!rest.empty() && rest[rest.size() - 1] == L'/')
        {
            rest.erase(rest.size() - 1);
        }
        request.action = StringUtil::ToLower(StringUtil::UrlDecode(rest));
        if (request.action.empty())
        {
            error = L"The URL has no action: " + url;
            return false;
        }

        size_t start = 0;
        while (start < query.size())
        {
            size_t end = query.find(L'&', start);
            if (end == std::wstring::npos)
            {
                end = query.size();
            }
            std::wstring pair = query.substr(start, end - start);
            if (!pair.empty())
            {
                size_t equals = pair.find(L'=');
                std::wstring key = equals == std::wstring::npos ? pair : pair.substr(0, equals);
                std::wstring value = equals == std::wstring::npos ? std::wstring() : pair.substr(equals + 1);
                key = StringUtil::ToLower(StringUtil::UrlDecode(key));
                if (!key.empty())
                {
                    request.parameters[key] = StringUtil::UrlDecode(value);
                }
            }
            start = end + 1;
        }
        return true;
    }
}
