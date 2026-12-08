#ifndef PLUTON_MD5_H
#define PLUTON_MD5_H

#include "core/Common.h"

namespace PLUTON_Player
{
    class Md5
    {
    public:
        static bool HashFile(const std::wstring& path, std::wstring& hash, std::wstring& error);
    };
}

#endif
