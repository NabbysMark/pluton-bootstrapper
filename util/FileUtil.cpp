#include "util/FileUtil.h"
#include "util/StringUtil.h"
#include <shlobj.h>

namespace PLUTON_Player
{
    std::wstring FileUtil::Combine(const std::wstring& left, const std::wstring& right)
    {
        if (left.empty())
        {
            return right;
        }
        if (right.empty())
        {
            return left;
        }
        wchar_t last = left[left.size() - 1];
        if (last == L'\\' || last == L'/')
        {
            return left + right;
        }
        return left + L"\\" + right;
    }

    std::wstring FileUtil::GetParent(const std::wstring& path)
    {
        std::wstring trimmed = path;
        while (trimmed.size() > 3 && (trimmed[trimmed.size() - 1] == L'\\' || trimmed[trimmed.size() - 1] == L'/'))
        {
            trimmed.erase(trimmed.size() - 1);
        }
        size_t slash = trimmed.find_last_of(L"\\/");
        if (slash == std::wstring::npos)
        {
            return std::wstring();
        }
        return trimmed.substr(0, slash);
    }

    bool FileUtil::FileExists(const std::wstring& path)
    {
        DWORD attributes = GetFileAttributesW(path.c_str());
        return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
    }

    bool FileUtil::DirectoryExists(const std::wstring& path)
    {
        DWORD attributes = GetFileAttributesW(path.c_str());
        return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    }

    bool FileUtil::CreateDirectories(const std::wstring& path)
    {
        if (path.empty())
        {
            return false;
        }
        if (DirectoryExists(path))
        {
            return true;
        }
        std::wstring parent = GetParent(path);
        if (!parent.empty() && parent != path && !DirectoryExists(parent))
        {
            if (!CreateDirectories(parent))
            {
                return false;
            }
        }
        if (CreateDirectoryW(path.c_str(), NULL))
        {
            return true;
        }
        return GetLastError() == ERROR_ALREADY_EXISTS && DirectoryExists(path);
    }

    bool FileUtil::DeleteFileIfExists(const std::wstring& path)
    {
        DWORD attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES)
        {
            return true;
        }
        if (attributes & FILE_ATTRIBUTE_READONLY)
        {
            SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
        }
        for (int attempt = 0; attempt < 5; attempt++)
        {
            if (DeleteFileW(path.c_str()))
            {
                return true;
            }
            DWORD error = GetLastError();
            if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
            {
                return true;
            }
            Sleep(100);
        }
        return false;
    }

    bool FileUtil::DeleteDirectory(const std::wstring& path)
    {
        DWORD attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES)
        {
            return true;
        }
        if ((attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
        {
            return DeleteFileIfExists(path);
        }

        bool success = true;
        if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0)
        {
            WIN32_FIND_DATAW data;
            HANDLE find = FindFirstFileW(Combine(path, L"*").c_str(), &data);
            if (find != INVALID_HANDLE_VALUE)
            {
                do
                {
                    std::wstring name = data.cFileName;
                    if (name == L"." || name == L"..")
                    {
                        continue;
                    }
                    std::wstring full = Combine(path, name);
                    if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                    {
                        if (!DeleteDirectory(full))
                        {
                            success = false;
                        }
                    }
                    else if (!DeleteFileIfExists(full))
                    {
                        success = false;
                    }
                }
                while (FindNextFileW(find, &data));
                FindClose(find);
            }
        }

        SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
        for (int attempt = 0; attempt < 5; attempt++)
        {
            if (RemoveDirectoryW(path.c_str()))
            {
                return success;
            }
            DWORD error = GetLastError();
            if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
            {
                return success;
            }
            Sleep(100);
        }
        return false;
    }

    std::wstring FileUtil::GetExecutablePath()
    {
        std::vector<wchar_t> buffer(MAX_PATH);
        for (;;)
        {
            DWORD length = GetModuleFileNameW(NULL, &buffer[0], (DWORD)buffer.size());
            if (length == 0)
            {
                return std::wstring();
            }
            if (length < buffer.size() - 1)
            {
                return std::wstring(&buffer[0], length);
            }
            buffer.resize(buffer.size() * 2);
        }
    }

    std::wstring FileUtil::GetErrorMessage(DWORD errorCode)
    {
        wchar_t* message = NULL;
        DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_IGNORE_INSERTS;
        HMODULE source = NULL;
        if (errorCode >= 12000 && errorCode <= 12200)
        {
            source = GetModuleHandleW(L"wininet.dll");
        }
        flags |= (source != NULL) ? FORMAT_MESSAGE_FROM_HMODULE : FORMAT_MESSAGE_FROM_SYSTEM;

        DWORD length = FormatMessageW(flags, source, errorCode, 0, (LPWSTR)&message, 0, NULL);
        std::wstring text;
        if (length > 0 && message != NULL)
        {
            text = StringUtil::Trim(message);
            LocalFree(message);
        }
        else
        {
            text = L"Unknown error";
        }
        return StringUtil::Format(L"%ls (error %lu)", text.c_str(), errorCode);
    }

    std::wstring FileUtil::GetRootDirectory()
    {
        wchar_t buffer[MAX_PATH * 2];
        DWORD length = GetEnvironmentVariableW(L"PLUTON_ROOT", buffer, MAX_PATH * 2);
        if (length > 0 && length < MAX_PATH * 2)
        {
            return buffer;
        }

        wchar_t folder[MAX_PATH];
        if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, folder)))
        {
            return Combine(folder, L"Pluton");
        }

        length = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH * 2);
        if (length == 0 || length >= MAX_PATH * 2)
        {
            length = GetEnvironmentVariableW(L"APPDATA", buffer, MAX_PATH * 2);
        }
        if (length > 0 && length < MAX_PATH * 2)
        {
            return Combine(buffer, L"Pluton");
        }
        return Combine(GetParent(GetExecutablePath()), L"Pluton");
    }

    std::wstring FileUtil::GetClientsDirectory()
    {
        return Combine(GetRootDirectory(), L"Clients");
    }

    std::wstring FileUtil::GetTempDirectory()
    {
        return Combine(GetRootDirectory(), L"Temp");
    }

    std::wstring FileUtil::GetLogFilePath()
    {
        return Combine(GetRootDirectory(), L"launcher.log");
    }
}
