#include "hash/Md5.h"
#include "util/FileUtil.h"
#include <wincrypt.h>

namespace PLUTON_Player
{
    bool Md5::HashFile(const std::wstring& path, std::wstring& hash, std::wstring& error)
    {
        hash.clear();

        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
        if (file == INVALID_HANDLE_VALUE)
        {
            error = L"Cannot open " + path + L": " + FileUtil::GetErrorMessage(GetLastError());
            return false;
        }

        HCRYPTPROV provider = 0;
        HCRYPTHASH hashObject = 0;
        bool success = false;

        if (!CryptAcquireContextW(&provider, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT))
        {
            error = L"CryptAcquireContext failed: " + FileUtil::GetErrorMessage(GetLastError());
        }
        else if (!CryptCreateHash(provider, CALG_MD5, 0, 0, &hashObject))
        {
            error = L"CryptCreateHash failed: " + FileUtil::GetErrorMessage(GetLastError());
        }
        else
        {
            std::vector<BYTE> buffer(64 * 1024);
            bool readOk = true;
            for (;;)
            {
                DWORD read = 0;
                if (!ReadFile(file, &buffer[0], (DWORD)buffer.size(), &read, NULL))
                {
                    error = L"Cannot read " + path + L": " + FileUtil::GetErrorMessage(GetLastError());
                    readOk = false;
                    break;
                }
                if (read == 0)
                {
                    break;
                }
                if (!CryptHashData(hashObject, &buffer[0], read, 0))
                {
                    error = L"CryptHashData failed: " + FileUtil::GetErrorMessage(GetLastError());
                    readOk = false;
                    break;
                }
            }

            if (readOk)
            {
                BYTE digest[16];
                DWORD digestLength = sizeof(digest);
                if (!CryptGetHashParam(hashObject, HP_HASHVAL, digest, &digestLength, 0) || digestLength != 16)
                {
                    error = L"CryptGetHashParam failed: " + FileUtil::GetErrorMessage(GetLastError());
                }
                else
                {
                    static const wchar_t hex[] = L"0123456789abcdef";
                    for (int i = 0; i < 16; i++)
                    {
                        hash += hex[digest[i] >> 4];
                        hash += hex[digest[i] & 15];
                    }
                    success = true;
                }
            }
        }

        if (hashObject != 0)
        {
            CryptDestroyHash(hashObject);
        }
        if (provider != 0)
        {
            CryptReleaseContext(provider, 0);
        }
        CloseHandle(file);
        return success;
    }
}
