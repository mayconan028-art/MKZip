// Media.cpp - detecção de .xex/.mp3/GOD e leitura do cabeçalho GOD.
//
// Formato GOD (SVOD), resumido: o jogo é um container formado por um
// arquivo de cabeçalho (pacote com mágica "CON ", "LIVE" ou "PIRS") e uma
// pasta irmã "<cabeçalho>.data" com os blocos de dados (Data0000,
// Data0001...). No conteúdo do console ele fica em
// Content\0000000000000000\<TitleID>\00007000\ (ou \00005000\ para jogos
// do Xbox original). Os campos do cabeçalho são big-endian (o Xbox 360 é
// big-endian); os deslocamentos usados aqui são os do cabeçalho do pacote:
// tipo de conteúdo, MediaID, TitleID, disco e nome do jogo em UTF-16BE.
#include "Media.h"
#include "Extract.h"

// Limite de entradas examinadas ao procurar um container numa pasta, para
// uma pasta enorme não travar a listagem.
static const int MAX_EXAMINED_ENTRIES = 256;

GodInfo::GodInfo()
    : valid(false), titleId(0), mediaId(0), contentType(0),
      disc(0), discs(0)
{
}

// ------------------------------------------------------------------ nomes

// Tira '\'/'/' do fim, sem desmontar a raiz ("Hdd:\" continua "Hdd:\").
static std::string TrimTrailingSlashes(const std::string& path)
{
    std::string p = path;
    while (p.size() > 1 &&
           (p[p.size() - 1] == '\\' || p[p.size() - 1] == '/') &&
           p[p.size() - 2] != ':')
        p.erase(p.size() - 1);
    return p;
}

static std::string BaseName(const std::string& path)
{
    return PathName(TrimTrailingSlashes(path));
}

// Nome da pasta pai ("Hdd:\a\00007000\jogo" -> "00007000"); "" se não houver.
static std::string ParentName(const std::string& path)
{
    std::string p = TrimTrailingSlashes(path);
    size_t pos = p.find_last_of("\\/");
    if (pos == std::string::npos || pos == 0) return std::string();
    std::string parent = p.substr(0, pos);
    if (!parent.empty() && parent[parent.size() - 1] == ':')
        return std::string();   // pai é a raiz, ex.: "Hdd:\jogo"
    return BaseName(parent);
}

static bool IsHex8(const std::string& s)
{
    if (s.size() != 8) return false;
    for (size_t i = 0; i < s.size(); ++i)
    {
        char c = s[i];
        bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                   (c >= 'A' && c <= 'F');
        if (!hex) return false;
    }
    return true;
}

// Existe a pasta irmã "<arquivo>.data" com o primeiro bloco (Data0000)?
// É a assinatura do container SVOD fora da árvore Content\...\<TitleID>.
static bool HasDataSibling(const std::string& filePath)
{
    std::string dataDir = filePath + ".data";
    bool isDir = false;
    if (!Plat::Exists(dataDir, &isDir) || !isDir) return false;
    isDir = false;
    return Plat::Exists(PathJoin(dataDir, "Data0000"), &isDir) && !isDir;
}

// ------------------------------------------------------- cabeçalho do GOD

static u32 ReadBE32(const u8* buf, int offset)
{
    return ((u32)buf[offset] << 24) | ((u32)buf[offset + 1] << 16) |
           ((u32)buf[offset + 2] << 8) | (u32)buf[offset + 3];
}

static void AppendUtf8(std::string& s, u32 cp)
{
    if (cp < 0x80)
    {
        s += (char)cp;
    }
    else if (cp < 0x800)
    {
        s += (char)(0xC0 | (cp >> 6));
        s += (char)(0x80 | (cp & 0x3F));
    }
    else if (cp < 0x10000)
    {
        s += (char)(0xE0 | (cp >> 12));
        s += (char)(0x80 | ((cp >> 6) & 0x3F));
        s += (char)(0x80 | (cp & 0x3F));
    }
    else
    {
        s += (char)(0xF0 | (cp >> 18));
        s += (char)(0x80 | ((cp >> 12) & 0x3F));
        s += (char)(0x80 | ((cp >> 6) & 0x3F));
        s += (char)(0x80 | (cp & 0x3F));
    }
}

// Nome do jogo: UTF-16BE a partir de 0x411, até 0x100 bytes, parado no
// primeiro NUL e com espaços aparados das pontas. Devolve UTF-8.
static std::string DecodeTitle(const u8* buf, int bytesRead)
{
    const int offset = 0x411;
    if (bytesRead <= offset) return std::string();
    int avail = bytesRead - offset;
    if (avail > 0x100) avail = 0x100;

    std::vector<u16> units;
    for (int i = 0; i + 1 < avail; i += 2)
    {
        u16 u = (u16)(((u16)buf[offset + i] << 8) | buf[offset + i + 1]);
        if (u == 0) break;
        units.push_back(u);
    }

    size_t begin = 0, end = units.size();
    while (begin < end &&
           (units[begin] == ' ' || units[begin] == '\t' ||
            units[begin] == '\r' || units[begin] == '\n' ||
            units[begin] == 0x00A0 || units[begin] == 0xFEFF))
        ++begin;
    while (end > begin &&
           (units[end - 1] == ' ' || units[end - 1] == '\t' ||
            units[end - 1] == '\r' || units[end - 1] == '\n' ||
            units[end - 1] == 0x00A0))
        --end;

    std::string title;
    for (size_t i = begin; i < end; ++i)
    {
        u32 cp = units[i];
        if (cp >= 0xD800 && cp <= 0xDBFF &&
            i + 1 < end && units[i + 1] >= 0xDC00 && units[i + 1] <= 0xDFFF)
        {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (units[i + 1] - 0xDC00);
            ++i;
        }
        else if (cp >= 0xD800 && cp <= 0xDFFF)
        {
            cp = 0xFFFD;   // substituto (surrogate) solto
        }
        AppendUtf8(title, cp);
    }
    return title;
}

bool ParseGodHeader(const std::string& path, GodInfo& out)
{
    out = GodInfo();
    out.headerPath = path;
    if (path.empty()) return false;

    void* f = Plat::FileOpenRead(path);
    if (!f) return false;
    u8 buf[0x1000];
    int total = 0;
    while (total < 0x1000)
    {
        int n = Plat::FileRead(f, buf + total, (unsigned)(0x1000 - total));
        if (n <= 0) break;
        total += n;
    }
    Plat::FileClose(f);

    // Precisa alcançar o fim do TitleID (0x360 + 4); disco/nome, se o
    // arquivo for mais curto que o cabeçalho completo, ficam vazios.
    if (total < 0x364) return false;

    bool magic = (buf[0] == 'C' && buf[1] == 'O' && buf[2] == 'N' && buf[3] == ' ') ||
                 (buf[0] == 'L' && buf[1] == 'I' && buf[2] == 'V' && buf[3] == 'E') ||
                 (buf[0] == 'P' && buf[1] == 'I' && buf[2] == 'R' && buf[3] == 'S');
    if (!magic) return false;

    u32 contentType = ReadBE32(buf, 0x344);
    if (contentType != 0x7000 && contentType != 0x5000) return false;

    u32 titleId = ReadBE32(buf, 0x360);
    if (titleId == 0) return false;

    out.valid       = true;
    out.contentType = contentType;
    out.mediaId     = ReadBE32(buf, 0x354);
    out.titleId     = titleId;
    out.disc        = total > 0x366 ? buf[0x366] : 0;
    out.discs       = total > 0x367 ? buf[0x367] : 0;
    out.title       = DecodeTitle(buf, total);
    return true;
}

// ----------------------------------------------------- procura do container

// Arquivos desta pasta (sem descer) com irmão ".data\Data0000" e cabeçalho
// válido. budget limita o total de entradas examinadas na procura inteira.
static bool ScanFolderForGod(const std::string& folder, GodInfo& out, int& budget)
{
    std::vector<DirEntry> entries;
    if (!Plat::ListDir(folder, entries)) return false;
    for (size_t i = 0; i < entries.size(); ++i)
    {
        if (budget <= 0) return false;
        --budget;
        if (entries[i].isDir || entries[i].name.empty() ||
            entries[i].name == "." || entries[i].name == "..")
            continue;
        std::string candidate = PathJoin(folder, entries[i].name);
        if (!HasDataSibling(candidate)) continue;
        GodInfo info;
        if (ParseGodHeader(candidate, info))
        {
            out = info;
            return true;
        }
    }
    return false;
}

bool FindGodLaunch(const std::string& folder, GodInfo& out)
{
    out = GodInfo();
    std::string dir = TrimTrailingSlashes(folder);
    if (dir.empty()) return false;

    int budget = MAX_EXAMINED_ENTRIES;

    // 1) container direto nesta pasta (ex.: já estamos em ...\00007000)
    if (ScanFolderForGod(dir, out, budget)) return true;

    // 2) pasta do TitleID: o container fica em 00007000 (GOD) ou
    //    00005000 (Xbox original)
    static const char* subFolders[2] = { "00007000", "00005000" };
    for (int i = 0; i < 2 && budget > 0; ++i)
        if (ScanFolderForGod(PathJoin(dir, subFolders[i]), out, budget))
            return true;

    // 3) a própria pasta de dados: o cabeçalho é o irmão sem ".data"
    std::string name = BaseName(dir);
    if (name.size() > 5 && EndsWithNoCase(name, ".data"))
    {
        std::string sibling = dir.substr(0, dir.size() - 5);
        bool isDir = false;
        if (Plat::Exists(PathJoin(dir, "Data0000"), &isDir) && !isDir)
        {
            isDir = false;
            if (Plat::Exists(sibling, &isDir) && !isDir)
            {
                GodInfo info;
                if (ParseGodHeader(sibling, info))
                {
                    out = info;
                    return true;
                }
            }
        }
    }

    out = GodInfo();
    return false;
}

// ---------------------------------------------------------------- detecção

ItemKind DetectItemKind(const std::string& name, const std::string& fullPath,
                        bool isDir, GodInfo* godOut)
{
    if (godOut) *godOut = GodInfo();

    std::string itemName = BaseName(name.empty() ? fullPath : name);

    if (isDir)
    {
        // Só pasta com cara de conteúdo do Xbox é varrida; pasta comum
        // não custa nenhuma leitura ao listar.
        bool looksGodFolder = IsHex8(itemName) ||
                              EqualsNoCase(itemName, "00007000") ||
                              EqualsNoCase(itemName, "00005000") ||
                              EndsWithNoCase(itemName, ".data");
        if (!looksGodFolder) return KIND_OTHER;
        GodInfo info;
        if (!FindGodLaunch(fullPath, info)) return KIND_OTHER;
        if (godOut) *godOut = info;
        return KIND_GOD;
    }

    if (EndsWithNoCase(itemName, ".xex")) return KIND_XEX;
    if (EndsWithNoCase(itemName, ".mp3")) return KIND_MP3;
    if (EndsWithNoCase(itemName, ".txt") || EndsWithNoCase(itemName, ".log") ||
        EndsWithNoCase(itemName, ".ini") || EndsWithNoCase(itemName, ".cfg"))
        return KIND_TEXT;

    bool byExtension = EndsWithNoCase(itemName, ".god");
    bool candidate = byExtension;
    if (!candidate && !fullPath.empty())
    {
        std::string parent = ParentName(fullPath);
        if (EqualsNoCase(parent, "00007000") ||
            EqualsNoCase(parent, "00005000"))
            candidate = true;
        else if (HasDataSibling(TrimTrailingSlashes(fullPath)))
            candidate = true;
    }
    if (!candidate) return KIND_OTHER;

    // Candidato a GOD: quem decide é o cabeçalho. A exceção é a extensão
    // ".god", que continua GOD mesmo com cabeçalho inválido (valid=false),
    // para a tela poder avisar em vez de esconder o item.
    GodInfo info;
    bool ok = ParseGodHeader(TrimTrailingSlashes(fullPath), info);
    if (godOut) *godOut = info;
    if (ok || byExtension) return KIND_GOD;
    return KIND_OTHER;
}

// ------------------------------------------------------------------- textos

const char* ItemKindLabel(ItemKind k)
{
    switch (k)
    {
    case KIND_XEX: return "XEX";
    case KIND_GOD: return "GOD";
    case KIND_MP3: return "MP3";
    case KIND_TEXT: return "TXT";
    default:       return "";
    }
}

const char* ItemKindDescription(ItemKind k)
{
    switch (k)
    {
    case KIND_XEX: return "Executável do Xbox 360";
    case KIND_GOD: return "Jogo GOD (Games on Demand)";
    case KIND_MP3: return "Música MP3";
    case KIND_TEXT: return "Arquivo de texto";
    default:       return "Arquivo";
    }
}

u32 ItemKindColor(ItemKind k)
{
    // Cores próprias (0xAARRGGBB) no tom do tema, sem incluir App.h.
    switch (k)
    {
    case KIND_XEX: return 0xFF3DDC84;   // verde do destaque do tema
    case KIND_GOD: return 0xFF2EC4B6;   // verde-azulado
    case KIND_MP3: return 0xFFF06292;   // rosa
    case KIND_TEXT: return 0xFF64B5F6;  // azul claro
    default:       return 0xFFA9B4C2;   // cinza, como os demais arquivos
    }
}

std::string TitleIdText(u32 titleId)
{
    char buf[16];
    StrFormat(buf, sizeof(buf), "%08X", (unsigned)titleId);
    return buf;
}
