#include <Poseidon/IO/PreprocC/Preproc.h>
#include <stdio.h>
#include <algorithm>
#include <climits>
#include <memory>
#include <string_view>
#include <Poseidon/Foundation/Framework/Log.hpp>

#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#endif

#define LexItem PreprocLexItem

namespace Poseidon
{
static LexItem IdentifierToken(std::string_view word)
{
    switch (word[0])
    {
        case 'd':
            if (word == "define")
                return lxDefine;
            break;
        case 'e':
            if (word == "else")
                return lxElse;
            if (word == "endif")
                return lxEndIf;
            break;
        case 'i':
            if (word == "include")
                return lxInclude;
            if (word == "ifdef")
                return lxIfDef;
            if (word == "ifndef")
                return lxIfNDef;
            break;
        case 'u':
            if (word == "undef")
                return lxUndef;
            break;
    }
    return lxText;
}

static char validIdChar(char chr, bool firstchar)
{
    if (firstchar)
    {
        return ((chr >= 'a' && chr <= 'z') || (chr >= 'A' && chr <= 'Z') || chr == '_');
    }
    else
    {
        return validIdChar(chr, true) || (chr >= '0' && chr <= '9');
    }
}

static char* scanString(QIStream& in, char* buffer, int size, const char* terminators)
{
    int i = in.get();
    int p = 0;
    size--;
    while (p < size && i != EOF && strchr(terminators, i) == nullptr)
    {
        buffer[p++] = (char)i;
        i = in.get();
    }
    if (i != EOF)
    {
        in.unget();
    }
    buffer[p++] = 0;
    return buffer;
}

static void SkipWhites(QIStream& in)
{
    int i;
    do
    {
        i = in.get();
    } while (i < 33 && i != EOF && i != '\n');
    if (i != EOF)
    {
        in.unget();
    }
}

static LexItem GetNext(QIStream& in, char* buffer, int size)
{
    int c = in.get();
    while (c == '\r')
        c = in.get();
    if (c == EOF)
        return lxEof;
    if (validIdChar(static_cast<char>(c), true))
    {
        const char* start = in.act() - 1;
        int length = 1;
        const int limit = std::min(size - 1, in.rest() + 1);
        while (length < limit && validIdChar(start[length], false))
            ++length;
        memcpy(buffer, start, length);
        buffer[length] = '\0';
        if (length > 1)
        {
            if (in.fail())
            {
                for (int i = 1; i < length; ++i)
                    in.get();
            }
            else
                in.seekg(length - 1, QIOS::cur);
        }
        if (!in.rest())
            in.get();
        return IdentifierToken(std::string_view(buffer, length));
    }

    buffer[0] = static_cast<char>(c);
    buffer[1] = '\0';
    switch (c)
    {
        case '(':
            return lxLeft;
        case ')':
            return lxRight;
        case ',':
            return lxComma;
        case '\n':
            return lxNewLine;
        case '"':
            return lxUhozy;
        case '<':
            return lxLevaZlomena;
        case '>':
            return lxPravaZlomena;
        case '#':
            if (in.get() == '#')
            {
                buffer[1] = '#';
                buffer[2] = '\0';
                return lx2Hash;
            }
            in.unget();
            return lxHash;
        case '/':
        case '\\':
        {
            int next = in.get();
            while (next == '\r')
                next = in.get();
            if ((c == '/' && (next == '/' || next == '*')) || (c == '\\' && next == '\n'))
            {
                buffer[1] = static_cast<char>(next);
                buffer[2] = '\0';
                if (c == '\\')
                    return lxLineBreak;
                return next == '/' ? lxBeginLineComment : lxBeginBlockComment;
            }
            in.unget();
            return lxUnknown;
        }
    }
    return lxUnknown;
}

static void CopyPlainRun(QIStream& in, QOStream& out, bool quoted)
{
    if (in.rest() == 0 || in.fail())
        return;
    const char* start = in.act();
    int count = 0;
    const int available = in.rest();
    if (quoted)
    {
        while (count < available)
        {
            const char c = start[count];
            if (c == '\0' || c == '\r' || c == '\n' || c == '"' || c == '\\' || c == '/')
                break;
            ++count;
        }
    }
    else
    {
        while (count < available)
        {
            const char c = start[count];
            if (c == '\0' || c == '\r' || c == '\n' || c == '"' || c == '\\' || c == '/' || c == '#' ||
                validIdChar(c, true))
                break;
            ++count;
        }
    }
    if (count > 0)
    {
        out.write(start, count);
        in.seekg(count, QIOS::cur);
    }
}

Preproc::Preproc(bool reportMissingInclude) : _reportMissingInclude(reportMissingInclude), filename("")
{
    out = nullptr;
    maclist = nullptr;
    recurse = 0;
    maxrecurse = 20;
}

void Preproc::MacroParam::SetValue(const char* val)
{
    if (!val)
    {
        val = "";
    }
    if (value)
    {
        free(value);
    }
    value = strDup(val);
}

void Preproc::DefineSymb::AddParam(const char* name)
{
    params.Add(RString(name));
}

bool Preproc::DefineSymb::SetParam(int position, const char* text, MacroParams& parlist)
{
    if (position >= params.Size())
    {
        return false;
    }

    MacroParam parameter(params[position]);
    parameter.SetValue(text);
    parlist.Add(parameter);
    return true;
}

static bool CopyPlainConfig(QIStream& in, QOStream& out)
{
    const int size = in.rest();
    if (size < 4096 || size >= INT_MAX - out.tellp() || in.fail())
        return false;
    const auto* begin = reinterpret_cast<const unsigned char*>(in.act());
    const auto* end = begin + size;
    if (memchr(begin, '#', size) || memchr(begin, '\0', size))
        return false;

    const std::unique_ptr<char[]> text(new char[static_cast<std::size_t>(size) + 1]);
    auto* write = text.get();
    *write++ = '\n';
    bool quoted = false;
    bool leading = true;
    for (const auto* read = begin; read != end;)
    {
        const auto* chunkEnd = read + 1;
#if defined(__SSE2__) || defined(_M_X64)
        if (!leading && end - read >= 16)
        {
            chunkEnd = read + 16;
            const auto part = _mm_loadu_si128(reinterpret_cast<const __m128i*>(read));
            const auto exceptional = _mm_or_si128(
                _mm_or_si128(_mm_cmpeq_epi8(part, _mm_set1_epi8('\r')), _mm_cmpeq_epi8(part, _mm_set1_epi8('\n'))),
                _mm_or_si128(_mm_cmpeq_epi8(part, _mm_set1_epi8('/')), _mm_cmpeq_epi8(part, _mm_set1_epi8('\\'))));
            if (_mm_movemask_epi8(exceptional) == 0)
            {
                auto quotes = static_cast<unsigned>(_mm_movemask_epi8(_mm_cmpeq_epi8(part, _mm_set1_epi8('"'))));
                quotes ^= quotes >> 8;
                quotes ^= quotes >> 4;
                quotes ^= quotes >> 2;
                quotes ^= quotes >> 1;
                quoted ^= (quotes & 1) != 0;
                _mm_storeu_si128(reinterpret_cast<__m128i*>(write), part);
                write += 16;
                read = chunkEnd;
                continue;
            }
        }
#endif
        for (; read != chunkEnd; ++read)
        {
            const auto c = *read;
            if (c == '\r' || (leading && c < 33 && c != '\n'))
                continue;
            if (c == '/' || c == '\\')
            {
                auto* next = read + 1;
                while (next != end && *next == '\r')
                    ++next;
                if (next != end && ((c == '/' && (*next == '/' || *next == '*')) || (c == '\\' && *next == '\n')))
                    return false;
            }
            quoted ^= c == '"';
            leading = c == '\n' && !quoted;
            *write++ = static_cast<char>(c);
        }
    }
    out.write(text.get(), static_cast<int>(write - text.get()));
    return true;
}

bool Preproc::Process(QOStream* out, const char* name, bool allowPlainText)
{
    const bool freshInput = this->out == nullptr;
    this->out = out;
    curline = 0;
    error = prNoError;
    filename = name;
    QIStream* in = OnEnterInclude(name);
    if (in == nullptr)
    {
        if (_reportMissingInclude)
            LOG_ERROR(Config, "Cannot include file {}", name);
        error = prStreamOpenError;
        return false;
    }
    if (allowPlainText && freshInput && CopyPlainConfig(*in, *out))
    {
        OnExitInclude(in);
        return true;
    }

    item = lxNewLine;
    AtBeginLine(*out);
    bool ret = GlobalScan(*in, out);
    OnExitInclude(in);
    return ret;
}

static int SkipBlockComment(QIStream& in)
{
    int lines = 0;
    int last = 0;
    int i = in.get();
    while (i != EOF && (last != '*' || i != '/'))
    {
        if (i == '\n')
        {
            lines++;
        }
        last = i;
        i = in.get();
    }
    return lines;
}

static void SkipLineComment(QIStream& in)
{
    int i = in.get();
    while (i != EOF && i != '\n')
    {
        i = in.get();
    }
    if (i != EOF)
    {
        in.unget();
    }
}

bool Preproc::GlobalScan(QIStream& in, QOStream* out)
{
    bool uvozovky = false;
    bool ok = true;
    for (;;)
    {
        if (item == lxEof)
        {
            return true;
        }
        if (item == lxUhozy)
        {
            uvozovky = !uvozovky;
        }
        if (uvozovky)
        {
            if (out)
            {
                (*out) << text;
                CopyPlainRun(in, *out, true);
            }
            ReadNext(in);
        }
        else
        {
            if (item == lxNewLine)
            {
                SkipWhites(in);
                ReadNext(in);
                if (item == lxHash)
                {
                    ReadNext(in);
                    SkipWhites(in);
                    switch (item)
                    {
                        case lxInclude:
                            if (out)
                            {
                                ReadNext(in);
                                ok = DoIncludeBlock(in);
                            }
                            break;
                        case lxDefine:
                            if (out)
                            {
                                ReadNext(in);
                                ok = DoDefineBlock(in);
                            }
                            break;
                        case lxIfDef:
                            if (out)
                            {
                                ReadNext(in);
                                ok = DoIfDefBlock(in, true);
                            }
                            break;
                        case lxIfNDef:
                            if (out)
                            {
                                ReadNext(in);
                                ok = DoIfDefBlock(in, false);
                            }
                            break;
                        case lxEndIf:
                        case lxElse:
                            error = prParseExit;
                            ok = false;
                            break;
                        case lxUndef:
                            if (out)
                            {
                                ReadNext(in);
                                ok = DoUndefBlock(in);
                            }
                            break;
                        default:
                            error = prInvalidPreprocessorCommand;
                            ok = false;
                            break;
                    }
                    if (!ok)
                    {
                        return false;
                    }
                }
                else if (out)
                {
                    out->put('\n');
                }
            }
            else if (item == lxBeginBlockComment)
            {
                curline += SkipBlockComment(in);
                ReadNext(in);
            }
            else if (item == lxBeginLineComment)
            {
                SkipLineComment(in);
                ReadNext(in);
            }
            else if (item == lxText)
            {
                if (out)
                {
                    TryExpandMacro(in, *out);
                }
                else
                {
                    ReadNext(in);
                }
            }
            else
            {
                if (out)
                {
                    (*out) << text;
                    CopyPlainRun(in, *out, false);
                }
                ReadNext(in);
            }
        }
    }
}

void Preproc::ReadNext(QIStream& in)
{
    item = GetNext(in, text, sizeof(text));
    if (item == lxNewLine || item == lxLineBreak || (item == lxEof && strchr(text, '\n') != nullptr))
    {
        curline++;
        AtBeginLine(*out);
    }
}

bool Preproc::DoIncludeBlock(QIStream& in)
{
    if (item != lxUhozy && item != lxLevaZlomena)
    {
        error = prIncludeError;
        return false;
    }
    const char* del = (item == lxUhozy) ? "\"" : ">";
    scanString(in, text, sizeof(text), del);
    int cline = curline;
    RString p = filename;
    if (Process(out, text))
    {
        ReadNext(in);
        curline = cline;
        filename = p;
        ReadNext(in);
        return true;
    }
    return false;
}

bool Preproc::DoDefineBlock(QIStream& in)
{
    DefineSymb defs(text, "");
    deftable.Add(defs);
    DefineSymb& ddf = deftable[text];
    ReadNext(in);
    if (item == lxLeft)
    {
        ReadDefineParams(in, ddf);
        if (item != lxRight)
        {
            error = prDefineError;
            return false;
        }
        SkipWhites(in);
        ReadNext(in);
    }
    if (text[0] == 32)
    {
        SkipWhites(in);
        ReadNext(in);
    }
    ReadDefineText(in, ddf);
    ddf.Unblock();
    return true;
}

Preproc::DefineSymb* Preproc::CreateExpandMacro(QIStream& in, MacTableList** params)
{
    DefineSymb& smb = deftable[text];
    if (deftable.IsNull(smb) || smb.Blocked())
    {
        return nullptr;
    }
    ReadNext(in);
    *params = nullptr;
    if (item == lxLeft)
    {
        int p = 0;
        *params = new MacTableList();
        ReadNext(in);
        RString g;
        if (_argumentDepth == _argumentBuffers.size())
            _argumentBuffers.emplace_back();
        QOStream& argument = _argumentBuffers[_argumentDepth++];
        struct RestoreArgumentDepth
        {
            std::size_t& depth;
            ~RestoreArgumentDepth() { --depth; }
        } restore{_argumentDepth};
        bool end;
        do
        {
            end = !LoadMacroParam(g, in, argument);
            if (!smb.SetParam(p++, g.Data(), **params))
            {
                error = prToManyParameters;
                delete *params;
                return nullptr;
            }
        } while (!end);
        if (smb.SetParam(p, "", **params))
        {
            error = prToFewParameters;
            delete *params;
            return nullptr;
        }
    }
    return &smb;
}

bool Preproc::LoadMacroParam(RString& p, QIStream& in, QOStream& out)
{
    error = prNoError;
    int zavorka = 0;
    bool uvozovky = false;
    out.rewind();
    for (;;)
    {
        switch (item)
        {
            case lxLeft:
                if (!uvozovky)
                {
                    zavorka++;
                }
                out << text;
                break;
            case lxRight:
                if (!uvozovky)
                {
                    zavorka--;
                }
                if (zavorka < 0)
                {
                    ReadNext(in);
                    out.put(0);
                    p = out.str();
                    return false;
                }
                else
                {
                    out << text;
                }
                break;
            case lxUhozy:
                uvozovky = !uvozovky;
                out << text;
                break;
            case lxComma:
                if (zavorka == 0 && !uvozovky)
                {
                    ReadNext(in);
                    out.put(0);
                    p = out.str();
                    return true;
                }
                break;
            case lxEof:
                error = prUnexceptedEndOfFile;
                return false;
            case lxText:
                if (!uvozovky)
                {
                    if (!TryExpandMacro(in, out))
                    {
                        return false;
                    }
                    continue;
                }
                else
                {
                    out << text;
                }
                break;
            default:
                out << text;
        }
        ReadNext(in);
    }
}

void Preproc::ReadDefineParams(QIStream& str, DefineSymb& def)
{
    SkipWhites(str);
    ReadNext(str);
    while (item == lxText)
    {
        def.AddParam(text);
        SkipWhites(str);
        ReadNext(str);
        if (item == lxComma)
        {
            SkipWhites(str);
            ReadNext(str);
        }
    }
}

void Preproc::ReadDefineText(QIStream& str, DefineSymb& def)
{
    QOStream& out = _definitionBuffer ? *_definitionBuffer : _definitionBuffer.emplace();
    out.rewind();
    while (item != lxNewLine && item != lxEof)
    {
        if (item == lxBeginLineComment)
        {
            SkipLineComment(str);
        }
        else if (item == lxBeginBlockComment)
        {
            curline += SkipBlockComment(str);
        }
        else if (item != lxLineBreak)
        {
            out << text;
        }
        ReadNext(str);
    }
    out.put(0);
    def.SetValue(out.str());
}

bool Preproc::TryExpandMacro(QIStream& in, QOStream& out)
{
    if (maclist)
    {
        const MacroParam& par = maclist->GetFromList(text);
        if (maclist->NotNull(par))
        {
            out << par.GetValue();
            ReadNext(in);
            return true;
        }
    }
    LexItem last = lxUnknown;
    MacTableList* params; // parametry tohoto makra
    DefineSymb* fnd = CreateExpandMacro(in, &params);
    bool uvozovky = false;
    if (fnd == nullptr)
    {
        out << text;
        ReadNext(in);
        return error == prNoError;
    }
    if (params)
    {
        if (maclist)
            maclist = maclist->Add(params);
        else
        {
            params->next = nullptr;
            maclist = params;
        }
    }
    fnd->Block();
    const char* expand = fnd->GetValue();
    QIStream local(expand, strlen(expand));
    LexItem it = item;
    char tt[128];
    strncpy(tt, text, 128);
    ReadNext(local);
    while (item != lxEof)
    {
        if (item == lxUhozy)
        {
            uvozovky = !uvozovky;
        }
        if (uvozovky)
        {
            out << text;
            CopyPlainRun(local, out, true);
            ReadNext(local);
        }
        else if (item == lxText)
        {
            LexItem itsave = item;
            if (last == lxHash)
            {
                out.put('"');
            }
            TryExpandMacro(local, out);
            if (last == lxHash)
            {
                out.put('"');
            }
            last = itsave;
        }
        else
        {
            if (item != lx2Hash && item != lxHash)
            {
                out << text;
            }
            last = item;
            if (item != lxHash)
                CopyPlainRun(local, out, false);
            ReadNext(local);
        }
    }
    item = it;
    strncpy(text, tt, 128);
    fnd->Unblock();
    if (params)
    {
        maclist = maclist->Remove();
    }
    return error == prNoError;
}

bool Preproc::DoIfDefBlock(QIStream& in, bool cond)
{
    if (item != lxText)
    {
        error = prUnexceptedSymbol;
        return false;
    }
    DefineSymb& def = deftable[text];
    bool skip = deftable.IsNull(def);
    if (!cond)
    {
        skip = !skip;
    }
    ReadNext(in);
    if (skip)
    {
        GlobalScan(in, nullptr);
    }
    else
    {
        GlobalScan(in, out);
    }
    if (error != prParseExit)
    {
        return false;
    }
    if (item == lxElse)
    {
        ReadNext(in);
        if (skip)
        {
            GlobalScan(in, out);
        }
        else
        {
            GlobalScan(in, nullptr);
        }
        if (error != prParseExit)
        {
            return false;
        }
    }
    if (item != lxEndIf)
    {
        error = prEndIfExcepted;
        return false;
    }
    ReadNext(in);
    return true;
}

bool Preproc::DoUndefBlock(QIStream& str)
{
    if (item != lxText)
    {
        error = prUnexceptedSymbol;
        return false;
    }
    deftable.Remove(text);
    ReadNext(str);
    return true;
}

} // namespace Poseidon
