#include "core/Common.h"
#include "core/Config.h"
#include "util/Console.h"
#include "util/FileUtil.h"
#include "ui/ProgressWindow.h"
#include "util/Protocol.h"
#include "util/StringUtil.h"
#include "util/VersionControl.h"
#include <process.h>
#include <shellapi.h>

namespace PLUTON_Player
{
    static const wchar_t* kJoinArguments = L"-a \"{baseUrl}/Login/Negotiate.ashx\" -t \"{ticket}\" -j \"{baseUrl}/game/join.ashx?jobid={jobid:url}&ticket={ticket:url}\"";
    static const wchar_t* kJoinArguments2015 = L"-a \"{baseUrl}/Login/Negotiate.ashx\" -t \"1\" -j \"{baseUrl}/game/join2015.ashx?jobid={jobid:url}&ticket={ticket:url}\"";
    static const wchar_t* kJoinArguments2016 = L"-a \"{baseUrl}/Login/Negotiate.ashx\" -t \"1\" -j \"{baseUrl}/game/PlaceLauncher.ashx?request=RequestGameJob&gameId={jobid:url}&ticket={ticket:url}\"";

    // id argue this is a shitty method but whatever
    static const wchar_t* GetJoinArguments(const std::wstring& year)
    {
        if (year == L"2016")
        {
            return kJoinArguments2016;
        }
        if (year == L"2015")
        {
            return kJoinArguments2015;
        }
        return kJoinArguments;
    }

    struct LaunchJob
    {
        bool joinMode;
        std::wstring year;
        ProtocolRequest request;
        bool success;
        std::wstring message;
    };

    static bool IsCommandLineSafe(const std::wstring& value)
    {
        for (size_t i = 0; i < value.size(); i++)
        {
            if (value[i] == L'"' || value[i] < 0x20)
            {
                return false;
            }
        }
        return value.empty() || value[value.size() - 1] != L'\\';
    }

    static std::wstring ReadBaseUrl(const std::wstring& clientDirectory)
    {
        std::wstring result = Config::DefaultBaseUrl();
        std::wstring path = FileUtil::Combine(clientDirectory, L"AppSettings.xml");
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (file == INVALID_HANDLE_VALUE)
        {
            return result;
        }
        char buffer[8192];
        DWORD read = 0;
        BOOL ok = ReadFile(file, buffer, sizeof(buffer) - 1, &read, NULL);
        CloseHandle(file);
        if (!ok)
        {
            return result;
        }

        std::wstring xml = StringUtil::FromUtf8(std::string(buffer, read));
        size_t start = xml.find(L"<BaseUrl>");
        size_t end = xml.find(L"</BaseUrl>");
        if (start != std::wstring::npos && end != std::wstring::npos && end > start)
        {
            std::wstring value = StringUtil::Trim(xml.substr(start + 9, end - start - 9));
            bool validScheme = StringUtil::StartsWithNoCase(value, L"http://") || StringUtil::StartsWithNoCase(value, L"https://");
            if (validScheme && IsCommandLineSafe(value) && value.find(L' ') == std::wstring::npos)
            {
                result = value;
            }
        }
        while (!result.empty() && result[result.size() - 1] == L'/')
        {
            result.erase(result.size() - 1);
        }
        return result;
    }

    static bool BuildArguments(const std::wstring& year, const ProtocolRequest& request, const std::wstring& baseUrl, bool redact, std::wstring& arguments, std::wstring& error)
    {
        arguments.clear();
        std::wstring templateText = GetJoinArguments(year);
        size_t pos = 0;
        while (pos < templateText.size())
        {
            size_t open = templateText.find(L'{', pos);
            if (open == std::wstring::npos)
            {
                arguments += templateText.substr(pos);
                break;
            }
            size_t close = templateText.find(L'}', open);
            if (close == std::wstring::npos)
            {
                arguments += templateText.substr(pos);
                break;
            }
            arguments += templateText.substr(pos, open - pos);

            std::wstring name = templateText.substr(open + 1, close - open - 1);
            bool urlEncode = false;
            size_t colon = name.find(L':');
            if (colon != std::wstring::npos)
            {
                urlEncode = name.substr(colon + 1) == L"url";
                name.erase(colon);
            }
            name = StringUtil::ToLower(name);

            std::wstring value;
            if (name == L"baseurl")
            {
                value = baseUrl;
            }
            else
            {
                value = request.Get(name);
                if (redact && name == L"ticket")
                {
                    value = L"[hidden]";
                }
                else if (urlEncode)
                {
                    value = StringUtil::UrlEncode(value);
                }
                else if (!IsCommandLineSafe(value))
                {
                    error = L"The parameter \"" + name + L"\" contains characters that are not allowed.";
                    return false;
                }
            }
            arguments += value;
            pos = close + 1;
        }
        return true;
    }

    static bool LaunchClient(const std::wstring& year, const ProtocolRequest& request, std::wstring& error)
    {
        std::wstring executable = VersionControl::GetClientExecutable(year);
        std::wstring directory = VersionControl::GetClientDirectory(year);
        std::wstring baseUrl = ReadBaseUrl(directory);

        std::wstring arguments;
        std::wstring logArguments;
        if (!BuildArguments(year, request, baseUrl, false, arguments, error) || !BuildArguments(year, request, baseUrl, true, logArguments, error))
        {
            return false;
        }

        Console::WriteLine(L"Launching \"" + executable + L"\" " + logArguments);
        std::wstring commandLine = L"\"" + executable + L"\" " + arguments;
        std::vector<wchar_t> buffer(commandLine.begin(), commandLine.end());
        buffer.push_back(L'\0');

        STARTUPINFOW startup;
        ZeroMemory(&startup, sizeof(startup));
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process;
        ZeroMemory(&process, sizeof(process));

        if (!CreateProcessW(executable.c_str(), &buffer[0], NULL, NULL, FALSE, 0, NULL, directory.c_str(), &startup, &process))
        {
            error = L"Cannot start " + executable + L": " + FileUtil::GetErrorMessage(GetLastError());
            return false;
        }
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return true;
    }

    static unsigned __stdcall WorkerThread(void* parameter)
    {
        LaunchJob* job = (LaunchJob*)parameter;

        HANDLE mutex = CreateMutexW(NULL, FALSE, L"Local\\PlutonPlayerUpdater");
        if (mutex != NULL)
        {
            ProgressWindow::SetStatus(L"Waiting for another PLUTON Player window...");
            WaitForSingleObject(mutex, INFINITE);
        }

        if (!job->joinMode)
        {
            job->success = VersionControl::UpdateClients();
            if (ProgressWindow::IsCancelled())
            {
                job->success = false;
                job->message = L"The update was cancelled.";
            }
            else if (job->success)
            {
                job->message = L"All clients are up to date.";
            }
            else
            {
                job->message = L"One or more clients could not be updated.\n\nDetails are in " + FileUtil::GetLogFilePath();
            }
        }
        else
        {
            bool updated = VersionControl::UpdateClient(job->year);
            if (ProgressWindow::IsCancelled())
            {
                job->success = false;
                job->message = L"Cancelled.";
            }
            else if (!VersionControl::IsClientInstalled(job->year))
            {
                job->success = false;
                job->message = L"The " + job->year + L" client is not installed and could not be downloaded.\n\nDetails are in " + FileUtil::GetLogFilePath();
            }
            else
            {
                if (!updated)
                {
                    Console::WriteLine(L"Update check failed; launching the installed " + job->year + L" client anyway.");
                }
                ProgressWindow::SetStatus(L"Launching the " + job->year + L" client...");
                ProgressWindow::SetDetail(L"");
                ProgressWindow::SetProgress(1, 1);
                std::wstring error;
                job->success = LaunchClient(job->year, job->request, error);
                job->message = error;
                if (!job->success)
                {
                    Console::WriteLine(L"Launch failed: " + error);
                }
            }
        }

        if (mutex != NULL)
        {
            ReleaseMutex(mutex);
            CloseHandle(mutex);
        }
        ProgressWindow::Close();
        return 0;
    }

    static int ShowError(const std::wstring& message)
    {
        Console::WriteLine(L"Error: " + message);
        MessageBoxW(NULL, message.c_str(), L"PLUTON Player", MB_OK | MB_ICONERROR);
        return 1;
    }

    static int Run(HINSTANCE instance)
    {
        FileUtil::CreateDirectories(FileUtil::GetRootDirectory());
        Console::Initialize(FileUtil::GetLogFilePath());
        Console::WriteLine(L"PLUTON Player started: " + std::wstring(GetCommandLineW()));

        std::wstring error;
        if (!Protocol::Register(error))
        {
            Console::WriteLine(L"Protocol registration failed: " + error);
        }

        int argumentCount = 0;
        LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);

        LaunchJob job;
        job.joinMode = false;
        job.success = false;

        if (arguments != NULL && argumentCount >= 2 && Protocol::IsProtocolUrl(arguments[1]))
        {
            std::wstring url = arguments[1];
            if (!Protocol::Parse(url, job.request, error))
            {
                LocalFree(arguments);
                return ShowError(error);
            }
            if (job.request.action != L"join")
            {
                LocalFree(arguments);
                return ShowError(L"Unsupported action \"" + job.request.action + L"\".");
            }
            job.year = job.request.Get(L"clientyear");
            if (job.year.empty())
            {
                job.year = Config::DefaultClientYear();
            }
            if (!Config::IsSupportedYear(job.year))
            {
                LocalFree(arguments);
                return ShowError(L"Unsupported client version \"" + job.year + L"\".");
            }
            if (job.request.Get(L"ticket").empty())
            {
                LocalFree(arguments);
                return ShowError(L"The join link is missing ticket.");
            }
            if (job.request.Get(L"jobId").empty())
            {
                LocalFree(arguments);
                return ShowError(L"The join link is missing jobId.");
            }
            job.joinMode = true;
            Console::WriteLine(L"Join request: jobId=" + job.request.Get(L"jobId") + L", client " + job.year);
        }
        if (arguments != NULL)
        {
            LocalFree(arguments);
        }

        if (!ProgressWindow::Create(instance, L"PLUTON Player"))
        {
            return ShowError(L"Cannot create the progress window: " + FileUtil::GetErrorMessage(GetLastError()));
        }

        unsigned threadId = 0;
        HANDLE thread = (HANDLE)_beginthreadex(NULL, 0, WorkerThread, &job, 0, &threadId);
        if (thread == NULL)
        {
            return ShowError(L"Cannot start the worker thread.");
        }
        ProgressWindow::RunMessageLoop();
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);

        if (!job.success)
        {
            if (!job.message.empty())
            {
                return ShowError(job.message);
            }
            return 1;
        }
        if (!job.joinMode)
        {
            Console::WriteLine(job.message);
            MessageBoxW(NULL, job.message.c_str(), L"PLUTON Player", MB_OK | MB_ICONINFORMATION);
        }
        return 0;
    }
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int)
{
    return PLUTON_Player::Run(instance);
}