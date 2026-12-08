#include "util/Zip.h"
#include "util/FileUtil.h"
#include "util/StringUtil.h"
#include <string.h>

namespace PLUTON_Player
{
    namespace
    {
        const int kMaxBits = 15;

        struct InflateState
        {
            const unsigned char* input;
            size_t inputLength;
            size_t inputPos;
            unsigned long bitBuffer;
            int bitCount;
            unsigned char* output;
            size_t outputLength;
            size_t outputPos;
            bool failed;
        };

        struct Huffman
        {
            short count[kMaxBits + 1];
            short symbol[320];
        };

        const short kLengthBase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
        const short kLengthExtra[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
        const unsigned short kDistBase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
        const short kDistExtra[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

        int GetBits(InflateState& s, int need)
        {
            unsigned long value = s.bitBuffer;
            while (s.bitCount < need)
            {
                if (s.inputPos >= s.inputLength)
                {
                    s.failed = true;
                    return 0;
                }
                value |= (unsigned long)s.input[s.inputPos++] << s.bitCount;
                s.bitCount += 8;
            }
            s.bitBuffer = value >> need;
            s.bitCount -= need;
            return (int)(value & ((1UL << need) - 1UL));
        }

        int BuildHuffman(Huffman& h, const short* lengths, int n)
        {
            short offsets[kMaxBits + 1];
            for (int len = 0; len <= kMaxBits; len++)
            {
                h.count[len] = 0;
            }
            for (int symbol = 0; symbol < n; symbol++)
            {
                h.count[lengths[symbol]]++;
            }
            if (h.count[0] == n)
            {
                return 0;
            }

            int left = 1;
            for (int len = 1; len <= kMaxBits; len++)
            {
                left <<= 1;
                left -= h.count[len];
                if (left < 0)
                {
                    return left;
                }
            }

            offsets[1] = 0;
            for (int len = 1; len < kMaxBits; len++)
            {
                offsets[len + 1] = (short)(offsets[len] + h.count[len]);
            }
            for (int symbol = 0; symbol < n; symbol++)
            {
                if (lengths[symbol] != 0)
                {
                    h.symbol[offsets[lengths[symbol]]++] = (short)symbol;
                }
            }
            return left;
        }

        int Decode(InflateState& s, const Huffman& h)
        {
            int code = 0;
            int first = 0;
            int index = 0;
            int len = 1;
            unsigned long bits = s.bitBuffer;
            int left = s.bitCount;
            const short* next = h.count + 1;

            for (;;)
            {
                while (left--)
                {
                    code |= (int)(bits & 1);
                    bits >>= 1;
                    int count = *next++;
                    if (code - count < first)
                    {
                        s.bitBuffer = bits;
                        s.bitCount = (s.bitCount - len) & 7;
                        return h.symbol[index + (code - first)];
                    }
                    index += count;
                    first += count;
                    first <<= 1;
                    code <<= 1;
                    len++;
                }
                left = (kMaxBits + 1) - len;
                if (left == 0)
                {
                    break;
                }
                if (s.inputPos >= s.inputLength)
                {
                    s.failed = true;
                    return -1;
                }
                bits = s.input[s.inputPos++];
                if (left > 8)
                {
                    left = 8;
                }
            }
            return -1;
        }

        bool Stored(InflateState& s)
        {
            s.bitBuffer = 0;
            s.bitCount = 0;
            if (s.inputPos + 4 > s.inputLength)
            {
                return false;
            }
            size_t length = s.input[s.inputPos] | (s.input[s.inputPos + 1] << 8);
            size_t complement = s.input[s.inputPos + 2] | (s.input[s.inputPos + 3] << 8);
            s.inputPos += 4;
            if (length != (~complement & 0xFFFF))
            {
                return false;
            }
            if (s.inputPos + length > s.inputLength || s.outputPos + length > s.outputLength)
            {
                return false;
            }
            if (length > 0)
            {
                memcpy(s.output + s.outputPos, s.input + s.inputPos, length);
            }
            s.inputPos += length;
            s.outputPos += length;
            return true;
        }

        bool Codes(InflateState& s, const Huffman& lengthCode, const Huffman& distanceCode)
        {
            for (;;)
            {
                int symbol = Decode(s, lengthCode);
                if (symbol < 0)
                {
                    return false;
                }
                if (symbol < 256)
                {
                    if (s.outputPos >= s.outputLength)
                    {
                        return false;
                    }
                    s.output[s.outputPos++] = (unsigned char)symbol;
                }
                else if (symbol == 256)
                {
                    return true;
                }
                else
                {
                    symbol -= 257;
                    if (symbol >= 29)
                    {
                        return false;
                    }
                    size_t length = kLengthBase[symbol] + GetBits(s, kLengthExtra[symbol]);

                    int distanceSymbol = Decode(s, distanceCode);
                    if (distanceSymbol < 0 || distanceSymbol >= 30)
                    {
                        return false;
                    }
                    size_t distance = kDistBase[distanceSymbol] + GetBits(s, kDistExtra[distanceSymbol]);
                    if (s.failed || distance > s.outputPos || s.outputPos + length > s.outputLength)
                    {
                        return false;
                    }

                    unsigned char* destination = s.output + s.outputPos;
                    const unsigned char* source = destination - distance;
                    for (size_t i = 0; i < length; i++)
                    {
                        destination[i] = source[i];
                    }
                    s.outputPos += length;
                }
            }
        }

        bool Fixed(InflateState& s)
        {
            Huffman lengthCode;
            Huffman distanceCode;
            short lengths[288];
            int symbol = 0;
            for (; symbol < 144; symbol++) lengths[symbol] = 8;
            for (; symbol < 256; symbol++) lengths[symbol] = 9;
            for (; symbol < 280; symbol++) lengths[symbol] = 7;
            for (; symbol < 288; symbol++) lengths[symbol] = 8;
            BuildHuffman(lengthCode, lengths, 288);
            for (symbol = 0; symbol < 30; symbol++) lengths[symbol] = 5;
            BuildHuffman(distanceCode, lengths, 30);
            return Codes(s, lengthCode, distanceCode);
        }

        bool Dynamic(InflateState& s)
        {
            static const short order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
            short lengths[320];
            Huffman lengthCode;
            Huffman distanceCode;

            int lengthCount = GetBits(s, 5) + 257;
            int distanceCount = GetBits(s, 5) + 1;
            int codeCount = GetBits(s, 4) + 4;
            if (s.failed || lengthCount > 286 || distanceCount > 30)
            {
                return false;
            }

            int index = 0;
            for (; index < codeCount; index++)
            {
                lengths[order[index]] = (short)GetBits(s, 3);
            }
            for (; index < 19; index++)
            {
                lengths[order[index]] = 0;
            }
            if (s.failed || BuildHuffman(lengthCode, lengths, 19) != 0)
            {
                return false;
            }

            index = 0;
            while (index < lengthCount + distanceCount)
            {
                int symbol = Decode(s, lengthCode);
                if (symbol < 0)
                {
                    return false;
                }
                if (symbol < 16)
                {
                    lengths[index++] = (short)symbol;
                    continue;
                }

                short value = 0;
                int repeat = 0;
                if (symbol == 16)
                {
                    if (index == 0)
                    {
                        return false;
                    }
                    value = lengths[index - 1];
                    repeat = 3 + GetBits(s, 2);
                }
                else if (symbol == 17)
                {
                    repeat = 3 + GetBits(s, 3);
                }
                else
                {
                    repeat = 11 + GetBits(s, 7);
                }
                if (s.failed || index + repeat > lengthCount + distanceCount)
                {
                    return false;
                }
                while (repeat-- > 0)
                {
                    lengths[index++] = value;
                }
            }

            if (lengths[256] == 0)
            {
                return false;
            }
            int result = BuildHuffman(lengthCode, lengths, lengthCount);
            if (result < 0 || (result > 0 && lengthCount - lengthCode.count[0] != 1))
            {
                return false;
            }
            result = BuildHuffman(distanceCode, lengths + lengthCount, distanceCount);
            if (result < 0 || (result > 0 && distanceCount - distanceCode.count[0] != 1))
            {
                return false;
            }
            return Codes(s, lengthCode, distanceCode);
        }

        unsigned long s_crcTable[256];
        bool s_crcTableReady = false;

        void BuildCrcTable()
        {
            for (unsigned long n = 0; n < 256; n++)
            {
                unsigned long c = n;
                for (int k = 0; k < 8; k++)
                {
                    c = (c & 1) ? (0xEDB88320UL ^ (c >> 1)) : (c >> 1);
                }
                s_crcTable[n] = c;
            }
            s_crcTableReady = true;
        }

        unsigned short ReadU16(const unsigned char* p)
        {
            return (unsigned short)(p[0] | (p[1] << 8));
        }

        unsigned long ReadU32(const unsigned char* p)
        {
            return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
        }

        bool ReadAt(HANDLE file, ULONGLONG offset, void* buffer, DWORD length)
        {
            LARGE_INTEGER position;
            position.QuadPart = (LONGLONG)offset;
            if (!SetFilePointerEx(file, position, NULL, FILE_BEGIN))
            {
                return false;
            }
            unsigned char* out = (unsigned char*)buffer;
            while (length > 0)
            {
                DWORD read = 0;
                if (!ReadFile(file, out, length, &read, NULL) || read == 0)
                {
                    return false;
                }
                out += read;
                length -= read;
            }
            return true;
        }

        bool WriteAll(HANDLE file, const unsigned char* data, size_t length)
        {
            while (length > 0)
            {
                DWORD chunk = length > (1 << 20) ? (1 << 20) : (DWORD)length;
                DWORD written = 0;
                if (!WriteFile(file, data, chunk, &written, NULL) || written == 0)
                {
                    return false;
                }
                data += written;
                length -= written;
            }
            return true;
        }

        struct ZipEntry
        {
            std::wstring name;
            bool isDirectory;
            unsigned short flags;
            unsigned short method;
            unsigned short dosTime;
            unsigned short dosDate;
            unsigned long crc;
            unsigned long compressedSize;
            unsigned long uncompressedSize;
            unsigned long localHeaderOffset;
        };

        bool IsSafeEntryName(const std::wstring& name)
        {
            if (name.empty() || name[0] == L'\\' || name.find(L':') != std::wstring::npos)
            {
                return false;
            }
            size_t start = 0;
            while (start <= name.size())
            {
                size_t end = name.find(L'\\', start);
                if (end == std::wstring::npos)
                {
                    end = name.size();
                }
                if (name.compare(start, end - start, L"..") == 0)
                {
                    return false;
                }
                start = end + 1;
            }
            return true;
        }
    }

    unsigned long Zip::Crc32(const unsigned char* data, size_t length)
    {
        if (!s_crcTableReady)
        {
            BuildCrcTable();
        }
        unsigned long crc = 0xFFFFFFFFUL;
        for (size_t i = 0; i < length; i++)
        {
            crc = s_crcTable[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
        }
        return crc ^ 0xFFFFFFFFUL;
    }

    bool Zip::Inflate(const unsigned char* input, size_t inputLength, unsigned char* output, size_t outputLength, size_t& produced)
    {
        InflateState s;
        s.input = input;
        s.inputLength = inputLength;
        s.inputPos = 0;
        s.bitBuffer = 0;
        s.bitCount = 0;
        s.output = output;
        s.outputLength = outputLength;
        s.outputPos = 0;
        s.failed = false;
        produced = 0;

        int last = 0;
        do
        {
            last = GetBits(s, 1);
            int type = GetBits(s, 2);
            if (s.failed)
            {
                return false;
            }

            bool ok = false;
            if (type == 0)
            {
                ok = Stored(s);
            }
            else if (type == 1)
            {
                ok = Fixed(s);
            }
            else if (type == 2)
            {
                ok = Dynamic(s);
            }
            if (!ok || s.failed)
            {
                return false;
            }
        }
        while (!last);

        produced = s.outputPos;
        return true;
    }

    bool Zip::ExtractToDirectory(const std::wstring& zipPath, const std::wstring& destination, ProgressCallback progress, void* context, std::wstring& error)
    {
        HANDLE file = CreateFileW(zipPath.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file == INVALID_HANDLE_VALUE)
        {
            error = L"Cannot open " + zipPath + L": " + FileUtil::GetErrorMessage(GetLastError());
            return false;
        }

        bool success = false;
        std::vector<ZipEntry> entries;
        ULONGLONG totalBytes = 0;

        do
        {
            LARGE_INTEGER fileSize;
            if (!GetFileSizeEx(file, &fileSize) || fileSize.QuadPart < 22)
            {
                error = L"The downloaded file is not a ZIP archive.";
                break;
            }
            ULONGLONG size = (ULONGLONG)fileSize.QuadPart;

            DWORD tailLength = (DWORD)(size < 65557 ? size : 65557);
            std::vector<unsigned char> tail(tailLength);
            if (!ReadAt(file, size - tailLength, &tail[0], tailLength))
            {
                error = L"Cannot read the ZIP archive.";
                break;
            }
            long eocd = -1;
            for (long i = (long)tailLength - 22; i >= 0; i--)
            {
                if (ReadU32(&tail[i]) == 0x06054B50UL)
                {
                    eocd = i;
                    break;
                }
            }
            if (eocd < 0)
            {
                error = L"The downloaded file is not a ZIP archive (no central directory).";
                break;
            }

            unsigned long entryCount = ReadU16(&tail[eocd + 10]);
            unsigned long directorySize = ReadU32(&tail[eocd + 12]);
            unsigned long directoryOffset = ReadU32(&tail[eocd + 16]);
            if (entryCount == 0xFFFF || directorySize == 0xFFFFFFFFUL || directoryOffset == 0xFFFFFFFFUL)
            {
                error = L"ZIP64 archives are not supported.";
                break;
            }
            if ((ULONGLONG)directoryOffset + directorySize > size || directorySize == 0)
            {
                error = L"The ZIP archive is corrupt (bad central directory).";
                break;
            }

            std::vector<unsigned char> directory(directorySize);
            if (!ReadAt(file, directoryOffset, &directory[0], directorySize))
            {
                error = L"Cannot read the ZIP central directory.";
                break;
            }

            bool parsed = true;
            size_t pos = 0;
            for (unsigned long i = 0; i < entryCount; i++)
            {
                if (pos + 46 > directory.size() || ReadU32(&directory[pos]) != 0x02014B50UL)
                {
                    error = L"The ZIP archive is corrupt (bad directory entry).";
                    parsed = false;
                    break;
                }
                const unsigned char* p = &directory[pos];
                ZipEntry entry;
                entry.flags = ReadU16(p + 8);
                entry.method = ReadU16(p + 10);
                entry.dosTime = ReadU16(p + 12);
                entry.dosDate = ReadU16(p + 14);
                entry.crc = ReadU32(p + 16);
                entry.compressedSize = ReadU32(p + 20);
                entry.uncompressedSize = ReadU32(p + 24);
                unsigned short nameLength = ReadU16(p + 28);
                unsigned short extraLength = ReadU16(p + 30);
                unsigned short commentLength = ReadU16(p + 32);
                entry.localHeaderOffset = ReadU32(p + 42);

                if (pos + 46 + nameLength > directory.size())
                {
                    error = L"The ZIP archive is corrupt (bad file name).";
                    parsed = false;
                    break;
                }

                const char* rawName = (const char*)(p + 46);
                if (entry.flags & 0x0800)
                {
                    entry.name = StringUtil::FromCodePage(rawName, nameLength, CP_UTF8);
                }
                else
                {
                    entry.name = StringUtil::FromCodePage(rawName, nameLength, 437);
                    if (entry.name.empty() && nameLength > 0)
                    {
                        entry.name = StringUtil::FromCodePage(rawName, nameLength, CP_ACP);
                    }
                }
                for (size_t c = 0; c < entry.name.size(); c++)
                {
                    if (entry.name[c] == L'/')
                    {
                        entry.name[c] = L'\\';
                    }
                }
                entry.isDirectory = !entry.name.empty() && entry.name[entry.name.size() - 1] == L'\\';
                while (!entry.name.empty() && entry.name[entry.name.size() - 1] == L'\\')
                {
                    entry.name.erase(entry.name.size() - 1);
                }

                if (!entry.name.empty())
                {
                    if (!IsSafeEntryName(entry.name))
                    {
                        error = L"The ZIP archive contains an unsafe path: " + entry.name;
                        parsed = false;
                        break;
                    }
                    if (entry.flags & 0x0001)
                    {
                        error = L"Encrypted ZIP entries are not supported: " + entry.name;
                        parsed = false;
                        break;
                    }
                    if (!entry.isDirectory && entry.method != 0 && entry.method != 8)
                    {
                        error = StringUtil::Format(L"Unsupported compression method %u for %ls", (unsigned)entry.method, entry.name.c_str());
                        parsed = false;
                        break;
                    }
                    if (entry.compressedSize == 0xFFFFFFFFUL || entry.uncompressedSize == 0xFFFFFFFFUL || entry.localHeaderOffset == 0xFFFFFFFFUL)
                    {
                        error = L"ZIP64 entries are not supported: " + entry.name;
                        parsed = false;
                        break;
                    }
                    entries.push_back(entry);
                    totalBytes += entry.uncompressedSize;
                }

                pos += 46 + nameLength + extraLength + commentLength;
            }
            if (!parsed)
            {
                break;
            }

            if (!FileUtil::CreateDirectories(destination))
            {
                error = L"Cannot create " + destination + L": " + FileUtil::GetErrorMessage(GetLastError());
                break;
            }

            std::vector<unsigned char> compressed;
            std::vector<unsigned char> uncompressed;
            ULONGLONG doneBytes = 0;
            bool extracted = true;

            if (progress != NULL && !progress(context, 0, totalBytes))
            {
                error = L"Cancelled by user.";
                break;
            }

            for (size_t i = 0; i < entries.size(); i++)
            {
                const ZipEntry& entry = entries[i];
                std::wstring target = FileUtil::Combine(destination, entry.name);

                if (entry.isDirectory)
                {
                    if (!FileUtil::CreateDirectories(target))
                    {
                        error = L"Cannot create " + target + L": " + FileUtil::GetErrorMessage(GetLastError());
                        extracted = false;
                        break;
                    }
                    continue;
                }

                unsigned char local[30];
                if (!ReadAt(file, entry.localHeaderOffset, local, 30) || ReadU32(local) != 0x04034B50UL)
                {
                    error = L"The ZIP archive is corrupt (bad local header for " + entry.name + L").";
                    extracted = false;
                    break;
                }
                ULONGLONG dataOffset = (ULONGLONG)entry.localHeaderOffset + 30 + ReadU16(local + 26) + ReadU16(local + 28);
                if (dataOffset + entry.compressedSize > size)
                {
                    error = L"The ZIP archive is truncated (" + entry.name + L").";
                    extracted = false;
                    break;
                }

                compressed.resize(entry.compressedSize + 1);
                uncompressed.resize(entry.uncompressedSize + 1);
                if (entry.compressedSize > 0 && !ReadAt(file, dataOffset, &compressed[0], entry.compressedSize))
                {
                    error = L"Cannot read " + entry.name + L" from the ZIP archive.";
                    extracted = false;
                    break;
                }

                size_t produced = 0;
                if (entry.method == 0)
                {
                    if (entry.compressedSize != entry.uncompressedSize)
                    {
                        error = L"The ZIP archive is corrupt (size mismatch for " + entry.name + L").";
                        extracted = false;
                        break;
                    }
                    if (entry.compressedSize > 0)
                    {
                        memcpy(&uncompressed[0], &compressed[0], entry.compressedSize);
                    }
                    produced = entry.compressedSize;
                }
                else if (!Inflate(&compressed[0], entry.compressedSize, &uncompressed[0], entry.uncompressedSize, produced))
                {
                    error = L"Cannot decompress " + entry.name + L" (corrupt data).";
                    extracted = false;
                    break;
                }

                if (produced != entry.uncompressedSize || Crc32(&uncompressed[0], produced) != entry.crc)
                {
                    error = L"CRC check failed for " + entry.name + L"; the download is corrupt.";
                    extracted = false;
                    break;
                }

                if (!FileUtil::CreateDirectories(FileUtil::GetParent(target)))
                {
                    error = L"Cannot create the folder for " + target + L": " + FileUtil::GetErrorMessage(GetLastError());
                    extracted = false;
                    break;
                }
                HANDLE out = CreateFileW(target.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
                if (out == INVALID_HANDLE_VALUE)
                {
                    error = L"Cannot create " + target + L": " + FileUtil::GetErrorMessage(GetLastError());
                    extracted = false;
                    break;
                }
                bool written = WriteAll(out, &uncompressed[0], produced);
                DWORD writeError = GetLastError();

                FILETIME localTime;
                FILETIME utcTime;
                if (DosDateTimeToFileTime(entry.dosDate, entry.dosTime, &localTime) && LocalFileTimeToFileTime(&localTime, &utcTime))
                {
                    SetFileTime(out, NULL, NULL, &utcTime);
                }
                CloseHandle(out);
                if (!written)
                {
                    error = L"Cannot write " + target + L": " + FileUtil::GetErrorMessage(writeError);
                    extracted = false;
                    break;
                }

                doneBytes += produced;
                if (progress != NULL && !progress(context, doneBytes, totalBytes))
                {
                    error = L"Cancelled by user.";
                    extracted = false;
                    break;
                }
            }

            success = extracted;
        }
        while (false);

        CloseHandle(file);
        return success;
    }
}
