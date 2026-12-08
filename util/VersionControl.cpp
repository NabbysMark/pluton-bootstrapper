#include "util/VersionControl.h"
#include "core/Config.h"
#include "util/Console.h"
#include "util/FileUtil.h"
#include "net/Http.h"
#include "hash/Md5.h"
#include "ui/ProgressWindow.h"
#include "util/StringUtil.h"
#include "util/Zip.h"

namespace PLUTON_Player
{
    static bool s_manifestLoaded = false;
    static bool s_cleanupDone = false;
    static std::map<std::wstring, std::wstring> s_manifest;

    struct ProgressContext
    {
        std::wstring verb;
        DWORD lastTick;
    };

    static bool OnProgress(void* context, ULONGLONG done, ULONGLONG total)
    {
        ProgressContext* progress = (ProgressContext*)context;
        ProgressWindow::SetProgress(done, total);

        DWORD now = GetTickCount();
        if (now - progress->lastTick >= 150 || (total > 0 && done >= total) || done == 0)
        {
            progress->lastTick = now;
            std::wstring detail;
            if (total > 0)
            {
                detail = StringUtil::Format(L"%ls %ls of %ls (%d%%)", progress->verb.c_str(), StringUtil::FormatBytes(done).c_str(), StringUtil::FormatBytes(total).c_str(), (int)(done * 100 / total));
            }
            else
            {
                detail = progress->verb + L" " + StringUtil::FormatBytes(done);
            }
            ProgressWindow::SetDetail(detail);
        }
        return !ProgressWindow::IsCancelled();
    }

    static bool IsMd5Hex(const std::wstring& text)
    {
        if (text.size() != 32)
        {
            return false;
        }
        for (size_t i = 0; i < text.size(); i++)
        {
            wchar_t c = text[i];
            if (!((c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f')))
            {
                return false;
            }
        }
        return true;
    }

    std::wstring VersionControl::GetClientDirectory(const std::wstring& year)
    {
        return FileUtil::Combine(FileUtil::GetClientsDirectory(), year);
    }

    std::wstring VersionControl::GetClientExecutable(const std::wstring& year)
    {
        return FileUtil::Combine(GetClientDirectory(year), Config::ClientExecutableName());
    }

    bool VersionControl::IsClientInstalled(const std::wstring& year)
    {
        return Config::IsSupportedYear(year) && FileUtil::FileExists(GetClientExecutable(year));
    }

    bool VersionControl::LoadManifest(std::wstring& error)
    {
        if (s_manifestLoaded)
        {
            return true;
        }

        ProgressWindow::SetStatus(L"Checking for updates...");
        ProgressWindow::SetDetail(L"");
        ProgressWindow::SetProgress(0, 0);

        std::wstring url = Config::GetManifestUrl();
        std::string body;
        if (!Http::DownloadString(url, body, error))
        {
            return false;
        }

        std::wstring text = StringUtil::FromUtf8(body);
        size_t start = 0;
        while (start < text.size())
        {
            size_t end = text.find(L'\n', start);
            if (end == std::wstring::npos)
            {
                end = text.size();
            }
            std::wstring line = StringUtil::Trim(text.substr(start, end - start));
            start = end + 1;

            if (line.empty() || line[0] == L'#')
            {
                continue;
            }
            size_t colon = line.find(L':');
            if (colon == std::wstring::npos)
            {
                Console::WriteLine(L"Ignoring malformed manifest line: " + line);
                continue;
            }
            std::wstring year = StringUtil::Trim(line.substr(0, colon));
            std::wstring hash = StringUtil::ToLower(StringUtil::Trim(line.substr(colon + 1)));
            if (!Config::IsSupportedYear(year))
            {
                Console::WriteLine(L"Ignoring unknown client version in manifest: " + year);
                continue;
            }
            if (!IsMd5Hex(hash))
            {
                Console::WriteLine(L"Ignoring invalid MD5 for " + year + L" in manifest: " + hash);
                continue;
            }
            s_manifest[year] = hash;
        }

        if (s_manifest.empty())
        {
            error = L"The version manifest at " + url + L" contains no valid entries.";
            return false;
        }
        s_manifestLoaded = true;
        return true;
    }

    bool VersionControl::UpdateClients()
    {
        CleanupStaleFiles();

        std::wstring error;
        if (!LoadManifest(error))
        {
            Console::WriteLine(L"Cannot load the version manifest: " + error);
            return false;
        }

        bool allSucceeded = true;
        for (int i = 0; i < Config::SupportedYearCount(); i++)
        {
            std::wstring year = Config::SupportedYear(i);
            if (s_manifest.find(year) == s_manifest.end())
            {
                Console::WriteLine(L"No manifest entry for " + year + L", skipping.");
                continue;
            }
            if (ProgressWindow::IsCancelled())
            {
                return false;
            }
            if (!UpdateClient(year))
            {
                allSucceeded = false;
            }
        }
        return allSucceeded;
    }

    bool VersionControl::UpdateClient(const std::wstring& year)
    {
        if (!Config::IsSupportedYear(year))
        {
            Console::WriteLine(L"Unsupported client version: " + year);
            return false;
        }
        CleanupStaleFiles();

        std::wstring error;
        if (!LoadManifest(error))
        {
            Console::WriteLine(L"Cannot load the version manifest: " + error);
            return false;
        }

        std::map<std::wstring, std::wstring>::const_iterator entry = s_manifest.find(year);
        if (entry == s_manifest.end())
        {
            Console::WriteLine(L"The manifest has no entry for " + year + L".");
            return false;
        }
        const std::wstring& expectedHash = entry->second;

        std::wstring executable = GetClientExecutable(year);
        if (FileUtil::FileExists(executable))
        {
            ProgressWindow::SetStatus(L"Checking the " + year + L" client...");
            std::wstring localHash;
            if (!Md5::HashFile(executable, localHash, error))
            {
                Console::WriteLine(L"Cannot hash " + executable + L": " + error);
            }
            else if (localHash == expectedHash)
            {
                Console::WriteLine(L"Client " + year + L" is up to date (" + localHash + L").");
                return true;
            }
            else
            {
                Console::WriteLine(L"Client " + year + L" is outdated (local " + localHash + L", manifest " + expectedHash + L").");
            }
        }
        else
        {
            Console::WriteLine(L"Client " + year + L" is not installed.");
        }

        return InstallClient(year, expectedHash);
    }

    bool VersionControl::InstallClient(const std::wstring& year, const std::wstring& expectedHash)
    {
        std::wstring tempDirectory = FileUtil::GetTempDirectory();
        std::wstring unique = StringUtil::Format(L"%ls_%lu_%lu", year.c_str(), GetCurrentProcessId(), GetTickCount());
        std::wstring zipPath = FileUtil::Combine(tempDirectory, unique + L".zip");
        std::wstring extractDirectory = FileUtil::Combine(tempDirectory, unique);
        std::wstring error;
        bool success = false;

        do
        {
            if (!FileUtil::CreateDirectories(tempDirectory))
            {
                error = L"Cannot create " + tempDirectory + L": " + FileUtil::GetErrorMessage(GetLastError());
                break;
            }

            std::wstring url = Config::GetClientZipUrl(year);
            Console::WriteLine(L"Downloading " + url);
            ProgressWindow::SetStatus(L"Downloading the " + year + L" client...");
            ProgressContext downloadProgress;
            downloadProgress.verb = L"Downloaded";
            downloadProgress.lastTick = 0;
            if (!Http::DownloadFile(url, zipPath, OnProgress, &downloadProgress, error))
            {
                break;
            }

            ProgressWindow::SetStatus(L"Extracting the " + year + L" client...");
            ProgressContext extractProgress;
            extractProgress.verb = L"Extracted";
            extractProgress.lastTick = 0;
            if (!Zip::ExtractToDirectory(zipPath, extractDirectory, OnProgress, &extractProgress, error))
            {
                break;
            }
            FileUtil::DeleteFileIfExists(zipPath);

            ProgressWindow::SetStatus(L"Verifying the " + year + L" client...");
            ProgressWindow::SetProgress(0, 0);
            ProgressWindow::SetDetail(L"");
            std::wstring clientRoot = FindClientRoot(extractDirectory);
            if (clientRoot.empty())
            {
                error = std::wstring(Config::ClientExecutableName()) + L" was not found in " + year + L".zip.";
                break;
            }

            std::wstring newHash;
            if (!Md5::HashFile(FileUtil::Combine(clientRoot, Config::ClientExecutableName()), newHash, error))
            {
                break;
            }
            if (newHash != expectedHash)
            {
                error = L"MD5 mismatch for the downloaded " + year + L" client (got " + newHash + L", manifest says " + expectedHash + L").";
                break;
            }

            ProgressWindow::SetStatus(L"Installing the " + year + L" client...");
            if (!ReplaceDirectory(clientRoot, GetClientDirectory(year), error))
            {
                break;
            }
            success = true;
        }
        while (false);

        FileUtil::DeleteFileIfExists(zipPath);
        FileUtil::DeleteDirectory(extractDirectory);

        if (success)
        {
            Console::WriteLine(L"Client " + year + L" installed (" + expectedHash + L").");
        }
        else
        {
            Console::WriteLine(L"Updating client " + year + L" failed: " + error);
        }
        return success;
    }

    std::wstring VersionControl::FindClientRoot(const std::wstring& extractDirectory)
    {
        if (FileUtil::FileExists(FileUtil::Combine(extractDirectory, Config::ClientExecutableName())))
        {
            return extractDirectory;
        }

        std::wstring found;
        int folders = 0;
        WIN32_FIND_DATAW data;
        HANDLE find = FindFirstFileW(FileUtil::Combine(extractDirectory, L"*").c_str(), &data);
        if (find != INVALID_HANDLE_VALUE)
        {
            do
            {
                std::wstring name = data.cFileName;
                if (name == L"." || name == L"..")
                {
                    continue;
                }
                if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                {
                    folders++;
                    std::wstring candidate = FileUtil::Combine(extractDirectory, name);
                    if (FileUtil::FileExists(FileUtil::Combine(candidate, Config::ClientExecutableName())))
                    {
                        found = candidate;
                    }
                }
            }
            while (FindNextFileW(find, &data));
            FindClose(find);
        }
        return folders == 1 ? found : std::wstring();
    }

    bool VersionControl::ReplaceDirectory(const std::wstring& newDirectory, const std::wstring& clientDirectory, std::wstring& error)
    {
        if (!FileUtil::CreateDirectories(FileUtil::GetParent(clientDirectory)))
        {
            error = L"Cannot create " + FileUtil::GetParent(clientDirectory) + L": " + FileUtil::GetErrorMessage(GetLastError());
            return false;
        }

        std::wstring backup = StringUtil::Format(L"%ls.old_%lu", clientDirectory.c_str(), GetTickCount());
        bool hadOld = FileUtil::DirectoryExists(clientDirectory);

        if (hadOld && !MoveFileExW(clientDirectory.c_str(), backup.c_str(), 0))
        {
            error = L"Cannot replace " + clientDirectory + L" (is the client still running?): " + FileUtil::GetErrorMessage(GetLastError());
            return false;
        }

        if (!MoveFileExW(newDirectory.c_str(), clientDirectory.c_str(), 0))
        {
            error = L"Cannot move the new client into " + clientDirectory + L": " + FileUtil::GetErrorMessage(GetLastError());
            if (hadOld && !MoveFileExW(backup.c_str(), clientDirectory.c_str(), 0))
            {
                error += L" Restoring the previous installation also failed; it is in " + backup;
            }
            return false;
        }

        if (hadOld && !FileUtil::DeleteDirectory(backup))
        {
            Console::WriteLine(L"Could not delete the previous installation at " + backup + L"; it will be removed next time.");
        }
        return true;
    }

    void VersionControl::CleanupStaleFiles()
    {
        if (s_cleanupDone)
        {
            return;
        }
        s_cleanupDone = true;

        FileUtil::DeleteDirectory(FileUtil::GetTempDirectory());

        std::wstring clients = FileUtil::GetClientsDirectory();
        WIN32_FIND_DATAW data;
        HANDLE find = FindFirstFileW(FileUtil::Combine(clients, L"*.old_*").c_str(), &data);
        if (find != INVALID_HANDLE_VALUE)
        {
            do
            {
                if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                {
                    FileUtil::DeleteDirectory(FileUtil::Combine(clients, data.cFileName));
                }
            }
            while (FindNextFileW(find, &data));
            FindClose(find);
        }
    }
}
