#ifndef PLUTON_CONSOLE_H
#define PLUTON_CONSOLE_H

#include "core/Common.h"

namespace PLUTON_Player
{
    class Console
    {
    public:
        static void Initialize(const std::wstring& logFilePath);
        static void WriteLine(const std::wstring& text);
    };
}

#endif
