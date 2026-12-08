#ifndef PLUTON_VERSIONCONTROL_H
#define PLUTON_VERSIONCONTROL_H

#include "core/Common.h"

namespace PLUTON_Player
{
    class VersionControl
    {
    public:
        static bool UpdateClients();

        static bool UpdateClient(const std::wstring& year);

        static bool IsClientInstalled(const std::wstring& year);
        static std::wstring GetClientDirectory(const std::wstring& year);
        static std::wstring GetClientExecutable(const std::wstring& year);

    private:
        static bool LoadManifest(std::wstring& error);
        static bool InstallClient(const std::wstring& year, const std::wstring& expectedHash);
        static bool ReplaceDirectory(const std::wstring& newDirectory, const std::wstring& clientDirectory, std::wstring& error);
        static std::wstring FindClientRoot(const std::wstring& extractDirectory);
        static void CleanupStaleFiles();
    };
}

#endif
