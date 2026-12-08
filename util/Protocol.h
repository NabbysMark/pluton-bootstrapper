#ifndef PLUTON_PROTOCOL_H
#define PLUTON_PROTOCOL_H

#include "core/Common.h"

namespace PLUTON_Player
{
    struct ProtocolRequest
    {
        std::wstring action;
        std::map<std::wstring, std::wstring> parameters;

        std::wstring Get(const std::wstring& key) const;
        bool Has(const std::wstring& key) const;
    };

    class Protocol
    {
    public:
        static bool Register(std::wstring& error);
        static bool IsProtocolUrl(const std::wstring& argument);
        static bool Parse(const std::wstring& url, ProtocolRequest& request, std::wstring& error);
    };
}

#endif
