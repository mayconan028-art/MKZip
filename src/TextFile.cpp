// TextFile.cpp - ver TextFile.h.
#include "TextFile.h"
#include "Extract.h"   // EndsWithNoCase, PathJoin, PathParent, PathName, StrFormat
#include "Gfx.h"       // Gfx_TextWidthN, g_font_body
#include <string.h>

bool IsTextFileName(const std::string& name)
{
    return EndsWithNoCase(name, ".txt") || EndsWithNoCase(name, ".log") ||
           EndsWithNoCase(name, ".ini") || EndsWithNoCase(name, ".cfg");
}

// ------------------------------------------------------------ codificação

static void AppendUtf8(std::string& out, unsigned cp)
{
    if (cp < 0x80) out += (char)cp;
    else if (cp < 0x800)
    {
        out += (char)(0xC0 | (cp >> 6));
        out += (char)(0x80 | (cp & 63));
    }
    else if (cp < 0x10000)
    {
        out += (char)(0xE0 | (cp >> 12));
        out += (char)(0x80 | ((cp >> 6) & 63));
        out += (char)(0x80 | (cp & 63));
    }
    else
    {
        out += (char)(0xF0 | (cp >> 18));
        out += (char)(0x80 | ((cp >> 12) & 63));
        out += (char)(0x80 | ((cp >> 6) & 63));
        out += (char)(0x80 | (cp & 63));
    }
}

// Lê um codepoint UTF-8 em s[i]; devolve o tamanho em bytes, ou 0 se
// não for UTF-8 válido ali. cp recebe o codepoint quando válido.
static int Utf8Step(const std::string& s, size_t i, unsigned* cp)
{
    unsigned char c = (unsigned char)s[i];
    if (c < 0x80) { *cp = c; return 1; }
    int n = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3
            : (c & 0xF8) == 0xF0 ? 4 : 0;
    if (!n || i + (size_t)n > s.size()) return 0;
    unsigned v = c & (0x7F >> n);
    for (int k = 1; k < n; ++k)
    {
        unsigned char cc = (unsigned char)s[i + k];
        if ((cc & 0xC0) != 0x80) return 0;
        v = (v << 6) | (cc & 63);
    }
    // rejeita forma longa demais e surrogates
    if ((n == 2 && v < 0x80) || (n == 3 && v < 0x800) ||
        (n == 4 && (v < 0x10000 || v > 0x10FFFF)) ||
        (v >= 0xD800 && v < 0xE000))
        return 0;
    *cp = v;
    return n;
}

static bool IsValidUtf8(const std::string& s)
{
    for (size_t i = 0; i < s.size();)
    {
        unsigned cp;
        int n = Utf8Step(s, i, &cp);
        if (!n) return false;
        i += (size_t)n;
    }
    return true;
}

int Text_LineChars(const std::string& line)
{
    int count = 0;
    for (size_t i = 0; i < line.size();)
    {
        unsigned cp;
        int n = Utf8Step(line, i, &cp);
        i += n ? (size_t)n : 1;
        ++count;
    }
    return count;
}

// bytes crus -> texto UTF-8, detectando a codificação
static std::string Decode(const std::string& raw, TextEncoding& enc)
{
    const unsigned char* b = (const unsigned char*)raw.data();
    size_t n = raw.size();
    if (n >= 2 && b[0] == 0xFF && b[1] == 0xFE) enc = TEXT_UTF16LE;
    else if (n >= 2 && b[0] == 0xFE && b[1] == 0xFF) enc = TEXT_UTF16BE;
    else if (n >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF)
    {
        enc = TEXT_UTF8_BOM;
        return raw.substr(3);
    }
    else
    {
        enc = IsValidUtf8(raw) ? TEXT_UTF8 : TEXT_LATIN1;
        if (enc == TEXT_UTF8) return raw;
        std::string out;
        out.reserve(n + n / 8);
        for (size_t i = 0; i < n; ++i) AppendUtf8(out, b[i]);
        return out;
    }
    // UTF-16 com BOM
    bool le = enc == TEXT_UTF16LE;
    std::string out;
    out.reserve(n);
    for (size_t i = 2; i + 1 < n; i += 2)
    {
        unsigned cp = le ? (unsigned)(b[i] | (b[i + 1] << 8))
                         : (unsigned)((b[i] << 8) | b[i + 1]);
        if (cp >= 0xD800 && cp < 0xDC00 && i + 3 < n)
        {
            unsigned lo = le ? (unsigned)(b[i + 2] | (b[i + 3] << 8))
                             : (unsigned)((b[i + 2] << 8) | b[i + 3]);
            if (lo >= 0xDC00 && lo < 0xE000)
            {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                i += 2;
            }
        }
        AppendUtf8(out, cp);
    }
    return out;
}

// texto UTF-8 -> bytes na codificação pedida
static std::string Encode(const std::string& utf8, TextEncoding enc)
{
    if (enc == TEXT_UTF8) return utf8;
    if (enc == TEXT_UTF8_BOM) return std::string("\xEF\xBB\xBF", 3) + utf8;
    std::string out;
    if (enc == TEXT_LATIN1)
    {
        out.reserve(utf8.size());
        for (size_t i = 0; i < utf8.size();)
        {
            unsigned cp;
            int step = Utf8Step(utf8, i, &cp);
            if (!step) { out += utf8[i]; ++i; continue; }
            i += (size_t)step;
            // fora do Latin-1 (ex.: … → — digitados no teclado): '?'
            out += (char)(cp <= 0xFF ? cp : '?');
        }
        return out;
    }
    bool le = enc == TEXT_UTF16LE;
    out += le ? "\xFF\xFE" : "\xFE\xFF";
    for (size_t i = 0; i < utf8.size();)
    {
        unsigned cp;
        int step = Utf8Step(utf8, i, &cp);
        if (!step) { cp = (unsigned char)utf8[i]; step = 1; }
        i += (size_t)step;
        unsigned units[2];
        int count = 1;
        if (cp >= 0x10000)
        {
            cp -= 0x10000;
            units[0] = 0xD800 + (cp >> 10);
            units[1] = 0xDC00 + (cp & 0x3FF);
            count = 2;
        }
        else units[0] = cp;
        for (int k = 0; k < count; ++k)
        {
            unsigned u = units[k];
            if (le) { out += (char)(u & 0xFF); out += (char)(u >> 8); }
            else    { out += (char)(u >> 8);   out += (char)(u & 0xFF); }
        }
    }
    return out;
}

// ------------------------------------------------------------------ carga

bool Text_Load(const std::string& path, TextDoc& doc, std::string& error)
{
    doc = TextDoc();
    doc.path = path;
    doc.name = PathName(path);
    void* f = Plat::FileOpenRead(path);
    if (!f)
    {
        error = "Não foi possível abrir " + doc.name + ".";
        return false;
    }
    s64 size = Plat::FileSize(f);
    doc.fileSize = size > 0 ? (u64)size : 0;
    doc.truncated = doc.fileSize > (u64)TEXT_MAX_BYTES;

    // lê em pedaços, sem carregar arquivo gigante inteiro na memória
    std::string raw;
    raw.reserve(doc.truncated ? (size_t)TEXT_MAX_BYTES
                              : (size_t)doc.fileSize);
    char buf[64 * 1024];
    while (raw.size() < (size_t)TEXT_MAX_BYTES)
    {
        unsigned want = sizeof(buf);
        size_t left = (size_t)TEXT_MAX_BYTES - raw.size();
        if (want > left) want = (unsigned)left;
        int r = Plat::FileRead(f, buf, want);
        if (r < 0)
        {
            Plat::FileClose(f);
            error = "Erro ao ler " + doc.name + ".";
            return false;
        }
        if (r == 0) break;
        raw.append(buf, (size_t)r);
    }
    Plat::FileClose(f);
    if (doc.fileSize == 0) doc.fileSize = raw.size();

    std::string text = Decode(raw, doc.encoding);
    // NUL solto (arquivo binário renomeado) vira espaço para não quebrar
    // o desenho; a edição continua possível nas outras linhas.
    for (size_t i = 0; i < text.size(); ++i)
        if (text[i] == 0) text[i] = ' ';

    doc.newline = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    doc.trailingNewline = !text.empty() && text[text.size() - 1] == '\n';

    size_t start = 0;
    while (start < text.size())
    {
        size_t nl = text.find('\n', start);
        if (nl == std::string::npos) nl = text.size();
        size_t end = nl;
        if (end > start && text[end - 1] == '\r') --end;
        doc.lines.push_back(text.substr(start, end - start));
        start = nl + 1;
    }
    if (doc.lines.empty()) doc.lines.push_back(std::string());
    return true;
}

std::string Text_Serialize(const TextDoc& doc)
{
    std::string text;
    for (size_t i = 0; i < doc.lines.size(); ++i)
    {
        if (i) text += doc.newline;
        text += doc.lines[i];
    }
    if (doc.trailingNewline && !doc.lines.empty()) text += doc.newline;
    return Encode(text, doc.encoding);
}

// ----------------------------------------------------------------- salvar

// nome de backup que caiba no FATX (42 caracteres), sem colidir
static std::string BackupPath(const TextDoc& doc)
{
    std::string dir = PathParent(doc.path);
    for (int i = 1; i < 100; ++i)
    {
        char suffix[16];
        if (i == 1) StrFormat(suffix, sizeof(suffix), ".bak");
        else StrFormat(suffix, sizeof(suffix), " (%d).bak", i);
        std::string name = doc.name;
        size_t maxName = 42 - strlen(suffix);
        if (name.size() > maxName) name = name.substr(0, maxName);
        std::string candidate = PathJoin(dir, name + suffix);
        bool isDir = false;
        if (!Plat::Exists(candidate, &isDir)) return candidate;
    }
    return std::string();
}

bool Text_Save(const TextDoc& doc, std::string& error, std::string* backupPath)
{
    if (doc.truncated)
    {
        error = "Este arquivo é grande demais para editar aqui "
                "(acima de 8 MB ele abre só para leitura).";
        return false;
    }
    std::string dir = PathParent(doc.path);
    std::string data = Text_Serialize(doc);

    // temporário livre na mesma pasta (nunca por cima de arquivo alheio)
    std::string tmp;
    for (int i = 1; i < 100 && tmp.empty(); ++i)
    {
        char name[24];
        StrFormat(name, sizeof(name), "~7ztmp%d.tmp", i);
        std::string candidate = PathJoin(dir, name);
        bool isDir = false;
        if (!Plat::Exists(candidate, &isDir)) tmp = candidate;
    }
    if (tmp.empty())
    {
        error = "Não foi possível salvar: a pasta está cheia de "
                "temporários. O arquivo original não foi mexido.";
        return false;
    }

    void* f = Plat::FileCreate(tmp);
    bool wrote = f && Plat::FileWrite(f, data.data(), (unsigned)data.size());
    if (f) Plat::FileClose(f);
    if (!wrote)
    {
        if (f) Plat::DeleteFile(tmp);
        error = "Não foi possível gravar em " + dir +
                " (pasta somente leitura ou sem espaço?). "
                "O arquivo original não foi mexido.";
        return false;
    }

    std::string backup = BackupPath(doc);
    if (backup.empty() || !Plat::RenameFile(doc.path, backup))
    {
        Plat::DeleteFile(tmp);
        error = "Não foi possível criar o backup de " + doc.name +
                ". O arquivo original não foi mexido.";
        return false;
    }
    if (!Plat::RenameFile(tmp, doc.path))
    {
        // desfaz: o original volta do backup
        Plat::RenameFile(backup, doc.path);
        Plat::DeleteFile(tmp);
        error = "Não foi possível concluir o salvamento de " + doc.name +
                ". O arquivo original foi mantido.";
        return false;
    }
    if (backupPath) *backupPath = backup;
    return true;
}

// ------------------------------------------------------------------ quebra

static std::string ExpandTabs(const std::string& line)
{
    if (line.find('\t') == std::string::npos) return line;
    std::string out;
    int col = 0;
    for (size_t i = 0; i < line.size(); ++i)
    {
        if (line[i] == '\t')
        {
            int spaces = 4 - (col % 4);
            out.append((size_t)spaces, ' ');
            col += spaces;
        }
        else
        {
            out += line[i];
            if ((line[i] & 0xC0) != 0x80) ++col;   // conta codepoints
        }
    }
    return out;
}

std::vector<TextDisplayLine> Text_Wrap(const TextDoc& doc, int maxWidthPx)
{
    std::vector<TextDisplayLine> out;
    for (size_t li = 0; li < doc.lines.size(); ++li)
    {
        std::string line = ExpandTabs(doc.lines[li]);
        bool first = true;
        size_t start = 0;
        while (true)
        {
            // maior trecho que cabe, quebrando em espaço quando dá
            size_t end = start, lastSpace = std::string::npos;
            while (end < line.size())
            {
                unsigned cp;
                int step = Utf8Step(line, end, &cp);
                if (!step) step = 1;
                size_t next = end + (size_t)step;
                if (Gfx_TextWidthN(g_font_body, line.data() + start,
                                   (int)(next - start)) > maxWidthPx)
                    break;
                if (line[end] == ' ') lastSpace = end;
                end = next;
            }
            TextDisplayLine dl;
            dl.logical = (int)li;
            dl.first = first;
            if (end >= line.size())
            {
                dl.text = line.substr(start);
                out.push_back(dl);
                break;
            }
            size_t cut = end;
            if (lastSpace != std::string::npos && lastSpace > start)
                cut = lastSpace;               // quebra na palavra
            if (cut == start)                  // nem um caractere coube
            {
                unsigned cp;
                int step = Utf8Step(line, start, &cp);
                cut = start + (step ? (size_t)step : 1);
            }
            dl.text = line.substr(start, cut - start);
            out.push_back(dl);
            first = false;
            start = cut;
            while (start < line.size() && line[start] == ' ') ++start;
            if (start >= line.size())
            {
                // linha terminava em espaços: não cria linha vazia extra
                break;
            }
        }
    }
    return out;
}
