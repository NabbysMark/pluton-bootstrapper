#ifndef PLUTON_CONFIG_H
#define PLUTON_CONFIG_H

#include "core/Common.h"

namespace PLUTON_Player
{
    class Config
    {
    public:
        // ez config if somebody wants to modify it
        static const wchar_t* DefaultSetupBaseUrl() { return L"https://setup.voxera.fit/clients/"; }
        static const wchar_t* ProtocolName() { return L"pluton-player"; }
        static const wchar_t* ClientExecutableName() { return L"PlutonPlayerBeta.exe"; }
        static const wchar_t* DefaultClientYear() { return L"2012"; }
        static const wchar_t* DefaultBaseUrl() { return L"http://www.voxera.fit"; }
        static const wchar_t* UserAgent() { return L"Pluton/WinInet"; }

        static bool AllowHttpFallback() { return true; }

        static int SupportedYearCount() { return 5; }
        static const wchar_t* SupportedYear(int index)
        {
            static const wchar_t* years[] = { L"2012", L"2013", L"2014", L"2015", L"2016" };
            return years[index];
        }

        static bool IsSupportedYear(const std::wstring& year)
        {
            for (int i = 0; i < SupportedYearCount(); i++)
            {
                if (year == SupportedYear(i))
                {
                    return true;
                }
            }
            return false;
        }

        static std::wstring GetSetupBaseUrl()
        {
            wchar_t buffer[1024];
            DWORD length = GetEnvironmentVariableW(L"PLUTON_SETUP_URL", buffer, 1024);
            std::wstring url;
            if (length > 0 && length < 1024)
            {
                url = buffer;
            }
            else
            {
                url = DefaultSetupBaseUrl();
            }
            if (url[url.size() - 1] != L'/')
            {
                url += L"/";
            }
            return url;
        }

        static std::wstring GetManifestUrl()
        {
            return GetSetupBaseUrl() + L"versions.txt";
        }

        static std::wstring GetClientZipUrl(const std::wstring& year)
        {
            return GetSetupBaseUrl() + year + L".zip";
        }
    };
}

#endif
