#include <Poseidon/IO/Streams/QStream.hpp>
#include <Poseidon/Foundation/Framework/DebugLog.hpp>
#include <Poseidon/Foundation/Types/Memtype.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>

namespace Poseidon
{
bool SSCompress::Decode(char* dst, long lensb, QIStream& in, bool reportErrors)
{
    if (lensb <= 0)
    {
        return true;
    }

    char* const begin = dst;
    char* const end = dst + lensb;
    if (in.fail() || in.rest() <= 0)
    {
        in.get();
        if (reportErrors)
            Fail("LZW: stream read failed");
        return false;
    }

    const auto* const input = reinterpret_cast<const unsigned char*>(in.act());
    const auto* const inputEnd = input + in.rest();
    const auto* next = input;
    const auto decodeMatch = [&](int low, int high, std::ptrdiff_t length)
    {
        const int encodedDistance = low | ((high & 0xf0) << 4);
        const int distance = encodedDistance ? encodedDistance : N;
        const auto produced = dst - begin;
        if (distance <= produced)
        {
            const char* source = dst - distance;
            if (distance >= length)
                std::memcpy(dst, source, length);
            else
                for (int i = 0; i < length; ++i)
                    dst[i] = source[i];
        }
        else
        {
            for (int i = 0; i < length; ++i)
            {
                const auto source = produced + i - distance;
                if (source >= 0)
                    dst[i] = begin[source];
                else
                {
                    // Negative positions refer to the initial dictionary before any bytes were decoded.
                    const int slot = (N - F + source) & (N - 1);
                    dst[i] = slot < N - F ? ' ' : static_cast<char>(text_buf[slot]);
                }
            }
        }
        dst += length;
    };

    constexpr int tokensPerFlag = 8;
    constexpr int maxBlockInput = 1 + tokensPerFlag * 2;
    constexpr int maxBlockOutput = tokensPerFlag * F;
    const std::less<const char*> before;
    const bool separateBuffers =
        !before(begin, reinterpret_cast<const char*>(inputEnd)) || !before(reinterpret_cast<const char*>(input), end);
    while (separateBuffers && inputEnd - next >= maxBlockInput && end - dst >= maxBlockOutput)
    {
        const unsigned flags = *next++;
        if (flags == 0xff)
        {
            std::memcpy(dst, next, tokensPerFlag);
            dst += tokensPerFlag;
            next += tokensPerFlag;
            continue;
        }

        for (unsigned bit = 1; bit <= 0x80; bit <<= 1)
        {
            if (flags & bit)
            {
                *dst++ = static_cast<char>(*next++);
            }
            else
            {
                const int low = *next++;
                const int high = *next++;
                decodeMatch(low, high, (high & 0x0f) + THRESHOLD + 1);
            }
        }
    }

    unsigned flags = 0;
    while (dst != end && next != inputEnd)
    {
        if (((flags >>= 1) & 256) == 0)
        {
            flags = *next++ | 0xff00;
            if (next == inputEnd)
                break;
        }
        if (flags & 1)
        {
            *dst++ = static_cast<char>(*next++);
        }
        else
        {
            const int low = *next++;
            if (next == inputEnd)
                break;
            const int high = *next++;
            const auto length = std::min<std::ptrdiff_t>((high & 0x0f) + THRESHOLD + 1, end - dst);
            decodeMatch(low, high, length);
        }
    }
    // The final F dictionary slots retain their values between decodes.
    const auto produced = dst - begin;
    for (int i = 0; i < F && i < produced; ++i)
        text_buf[N - F + i] = begin[produced - 1 - ((produced - 1 - i) & (N - 1))];

    in.seekg(static_cast<int>(next - input), QIOS::cur);
    if (dst != end)
    {
        in.get();
        if (reportErrors)
            Fail("LZW: stream read failed");
        return false;
    }

    std::uint32_t expectedChecksum;
    in.read(&expectedChecksum, sizeof(expectedChecksum));
    if (in.fail() || in.eof())
    {
        if (reportErrors)
            Fail("LZW: end of stream");
        return false;
    }
    std::uint32_t checksum = 0;
    for (const char* p = begin; p != end; ++p)
        checksum += static_cast<unsigned char>(*p);
    if (expectedChecksum != checksum)
    {
        if (reportErrors)
            Fail("Checksum");
        return false;
    }
    return true;
}

#define lson(n) (lsons[n])
#define rson(n) (rsons[n])
#define dad(n) (dads[n])
#define NIL N

void SSCompress::InitTree()
{
    int i;

    for (i = N + 1; i <= N + 256; i++)
    {
        rsons[i] = NIL;
    }
    for (i = 0; i < N; i++)
    {
        dads[i] = NIL;
    }
}

void SSCompress::InsertNode(int r)
{
    int i, p, cmp;
    byte* key;

    cmp = 1;
    key = &text_buf[r];
    p = (N + 1 + key[0]);
    rson(r) = lson(r) = NIL;
    match_len = 0;
    for (;;)
    {
        if (cmp)
        {
            if (rson(p) != NIL)
            {
                p = rson(p);
            }
            else
            {
                rson(p) = r;
                dad(r) = p;
                return;
            }
        }
        else
        {
            if (lson(p) != NIL)
            {
                p = lson(p);
            }
            else
            {
                lson(p) = r;
                dad(r) = p;
                return;
            }
        }
        {
            byte* tbp = &text_buf[p + 1];
            byte* kp = &key[1];
            for (i = 1; i < F; i++)
            {
                if (*kp++ != *tbp++)
                {
                    cmp = kp[-1] >= tbp[-1];
                    break;
                }
            }
            if (i > match_len)
            {
                match_position = p;
                if ((match_len = i) >= F)
                {
                    break;
                }
            }
        }
    }
    dad(r) = dad(p);
    lson(r) = lson(p);
    rson(r) = rson(p);
    dad(lson(p)) = r;
    dad(rson(p)) = r;
    if (rson(dad(p)) == p)
    {
        rson(dad(p)) = r;
    }
    else
    {
        lson(dad(p)) = r;
    }
    dad(p) = NIL; /* remove p */
}

void SSCompress::DeleteNode(int p)
{
    int q;
    if (dad(p) == NIL)
    {
        return; /* not in tree */
    }
    if (rson(p) == NIL)
    {
        q = lson(p);
    }
    else if (lson(p) == NIL)
    {
        q = rson(p);
    }
    else
    {
        q = lson(p);
        if (rson(q) != NIL)
        {
            do
            {
                q = rson(q);
            } while (rson(q) != NIL);
            rson(dad(q)) = lson(q);
            dad(lson(q)) = dad(q);
            lson(q) = lson(p);
            dad(lson(p)) = q;
        }
        rson(q) = rson(p);
        dad(rson(p)) = q;
    }
    dad(q) = dad(p);
    if (rson(dad(p)) == p)
    {
        rson(dad(p)) = q;
    }
    else
    {
        lson(dad(p)) = q;
    }
    dad(p) = NIL;
}

#define NextByte(data, lensb) (--lensb >= 0 ? (unsigned char)*data++ : -1)

void SSCompress::Encode(QOStream& out, const char* data, long lensb)
{
    int i, c, len, r, s, last_match_len, CPtr;
    unsigned char CBuf[17];
    unsigned char mask;
    int textsize;
    int csum;
    if (lensb == 0)
    {
        return;
    }
    textsize = 0;
    InitTree();
    csum = 0;
    CBuf[0] = 0;
    CPtr = mask = 1;
    s = 0;
    r = N - F;
    long origLen = lensb;
    for (i = s; i < r; i++)
    {
        text_buf[i] = ' ';
    }
    for (len = 0; len < F && (c = NextByte(data, lensb)) >= 0; len++)
    {
        text_buf[r + len] = (unsigned char)c;
        csum += (unsigned char)c;
    }
    textsize = len;
    PoseidonAssert(textsize != 0);
    for (i = 1; i <= F; i++)
    {
        InsertNode(r - i);
    }
    InsertNode(r);
    do
    {
        if (match_len > len)
        {
            match_len = len;
        }
        if (match_len <= THRESHOLD)
        {
            match_len = 1;
            CBuf[0] |= mask;
            CBuf[CPtr++] = text_buf[r];
        }
        else
        {
            int mp = (r - match_position) & (N - 1);
            CBuf[CPtr++] = (unsigned char)mp;
            CBuf[CPtr++] = (unsigned char)(((mp >> 4) & 0xf0) | (match_len - (THRESHOLD + 1)));
        }
        if ((mask <<= 1) == 0)
        {
            out.write(CBuf, CPtr);
            CBuf[0] = 0;
            CPtr = mask = 1;
        }
        last_match_len = match_len;
        for (i = 0; i < last_match_len && (c = NextByte(data, lensb)) >= 0; i++)
        {
            DeleteNode(s); /* Delete old strings and read new chars */
            text_buf[s] = (unsigned char)c;
            csum += (unsigned char)c;
            if (s < F - 1)
            {
                text_buf[s + N] = (unsigned char)c; /* beg. of buf. */
            }
            s++;
            s &= N - 1;
            r++;
            r &= N - 1;
            InsertNode(r);
        }
        textsize += i;
        while (i++ < last_match_len)
        {
            DeleteNode(s); /* EOF => no need to read, but */
            s++;
            s &= N - 1;
            r++;
            r &= N - 1;
            if (--len)
            {
                InsertNode(r); /* buffer may not be empty. */
            }
        }
    } while (len > 0);
    PoseidonAssert(textsize == origLen);
    if (CPtr > 1)
    {
        out.write(CBuf, CPtr);
    }
    out.write(&csum, sizeof(csum));
    PoseidonAssert(lensb <= 0);
}

} // namespace Poseidon
