#ifndef PLUTON_ZIP_H
#define PLUTON_ZIP_H

#include "core/Common.h"

namespace PLUTON_Player
{
    class Zip
    {
    public:
        static bool ExtractToDirectory(const std::wstring& zipPath, const std::wstring& destination, ProgressCallback progress, void* context, std::wstring& error);

        static bool Inflate(const unsigned char* input, size_t inputLength, unsigned char* output, size_t outputLength, size_t& produced);

        static unsigned long Crc32(const unsigned char* data, size_t length);
    };
}

#endif
