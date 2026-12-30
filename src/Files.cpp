// Files.cpp - copiar/colar recursivo e excluir recursivo (ver Files.h).
#include "Files.h"
#include <string.h>
#include <ctype.h>

// ------------------------------------------------------------------ regras

bool IsDriveRoot(const std::string& path)
{
    // "Hdd:\" / "Usb0:\" / "Dvd:\" — e também sem a barra final
    size_t colon = path.find(':');
    if (colon == std::string::npos || colon == 0) return false;
    if (path.find('\\') != colon + 1 && path.size() != colon + 1) return false;
    return path.size() == colon + 1 ||
           (path.size() == colon + 2 && path[colon + 1] == '\\');
}

static std::string NormPath(const std::string& p)
{
    std::string s = p;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '/') s[i] = '\\';
        s[i] = (char)tolower((unsigned char)s[i]);
    }
    while (s.size() > 1 && s[s.size() - 1] == '\\' && s[s.size() - 2] != ':')
        s.erase(s.size() - 1);
    return s;
}

bool PathIsInside(const std::string& child, const std::string& parent)
{
    std::string c = NormPath(child), p = NormPath(parent);
    if (c == p) return true;
    if (c.size() <= p.size() || c.compare(0, p.size(), p) != 0) return false;
    return p[p.size() - 1] == '\\' || c[p.size()] == '\\';
}

bool SameDrivePath(const std::string& a, const std::string& b)
{
    size_t ca = a.find(':'), cb = b.find(':');
    if (ca == std::string::npos || cb == std::string::npos || ca != cb)
        return false;
    for (size_t i = 0; i < ca; ++i)
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i]))
            return false;
    return true;
}

bool FatxNameIsValid(const std::string& name, std::string* why)
{
    static const char* ok = "!#$%&'()-.@[]^_`{}~ ";
    if (name.empty())
    { if (why) *why = "O nome não pode ficar vazio."; return false; }
    if (name.size() > 42)
    { if (why) *why = "O nome pode ter no máximo 42 caracteres (regra do Xbox)."; return false; }
    if (name == "." || name == "..")
    { if (why) *why = "Esse nome não é permitido."; return false; }
    for (size_t i = 0; i < name.size(); ++i)
    {
        unsigned char ch = (unsigned char)name[i];
        if (!isalnum(ch) && !strchr(ok, ch))
        {
            if (why) *why = "Use só letras, números e estes símbolos: ! # $ % & ' ( ) - . @ [ ] ^ _ ` { } ~";
            return false;
        }
    }
    if (name[0] == ' ' || name[name.size() - 1] == ' ' || name[name.size() - 1] == '.')
    { if (why) *why = "O nome não pode começar nem terminar com espaço, nem terminar com ponto."; return false; }
    return true;
}

std::string UniqueDestPath(const std::string& dir, const std::string& name, bool* renamed)
{
    std::string dest = PathJoin(dir, name);
    bool isDir = false;
    if (!Plat::Exists(dest, &isDir))
    {
        if (renamed) *renamed = false;
        return dest;
    }
    // "jogo.xex" -> "jogo (2).xex"; pasta sem extensão -> "pasta (2)"
    size_t dot = name.find_last_of('.');
    std::string stem = name, ext;
    if (dot != std::string::npos && dot > 0 && name.size() - dot <= 10)
    {
        stem = name.substr(0, dot);
        ext = name.substr(dot);
    }
    for (int n = 2; n < 1000; ++n)
    {
        char suffix[16];
        StrFormat(suffix, sizeof(suffix), " (%d)", n);
        std::string s = stem;
        if (s.size() + strlen(suffix) + ext.size() > 42)
            s.erase(42 - strlen(suffix) - ext.size());
        dest = PathJoin(dir, s + suffix + ext);
        if (!Plat::Exists(dest, &isDir))
        {
            if (renamed) *renamed = true;
            return dest;
        }
    }
    if (renamed) *renamed = true;
    return dest;
}

// ------------------------------------------------------------------ estado

static void SetCurrent(FileJob* j, const std::string& name)
{
    Plat::MutexLock(j->mutex);
    j->current = name;
    Plat::MutexUnlock(j->mutex);
}

static void Fail(FileJob* j, const std::string& msg)
{
    Plat::MutexLock(j->mutex);
    if (j->error.empty()) j->error = msg;
    Plat::MutexUnlock(j->mutex);
    Plat::Log("Erro de arquivo: %s", msg.c_str());
}

std::string FileJob_Current(FileJob* j)
{
    Plat::MutexLock(j->mutex);
    std::string s = j->current;
    Plat::MutexUnlock(j->mutex);
    return s;
}

std::string FileJob_Error(FileJob* j)
{
    Plat::MutexLock(j->mutex);
    std::string s = j->error;
    Plat::MutexUnlock(j->mutex);
    return s;
}

// ------------------------------------------------------------------ varredura

struct Item
{
    std::string src;
    std::string dst;     // copiar apenas
    bool        isDir;
    u64         size;
};

// Lista recursiva (pasta antes do conteúdo). Devolve false se não der para ler.
static bool Scan(FileJob* j, const std::string& src, const std::string& dst, bool isDir,
                 std::vector<Item>& out)
{
    Item it;
    it.src = src;
    it.dst = dst;
    it.isDir = isDir;
    it.size = 0;
    if (!isDir)
    {
        void* h = Plat::FileOpenRead(src);
        if (h) { it.size = (u64)Plat::FileSize(h); Plat::FileClose(h); }
    }
    out.push_back(it);
    if (!isDir) return true;

    std::vector<DirEntry> entries;
    if (!Plat::ListDir(src, entries))
    {
        Fail(j, "Não foi possível ler a pasta " + PathName(src));
        return false;
    }
    for (size_t i = 0; i < entries.size() && !j->cancel; ++i)
    {
        std::string childSrc = PathJoin(src, entries[i].name);
        std::string childDst;
        if (!dst.empty())
        {
            bool changed = false;
            std::string safe = FatxSafeName(entries[i].name, &changed);
            if (changed) j->renamed = true;
            childDst = PathJoin(dst, safe);
        }
        if (!Scan(j, childSrc, childDst, entries[i].isDir, out))
            return false;
    }
    return true;
}

static bool CheckFreeSpace(FileJob* j, const std::string& dstDir, u64 needed)
{
    u64 freeB = 0, total = 0;
    std::string root = dstDir.substr(0, dstDir.find(':') + 2);   // "Hdd:\"
    if (!Plat::FreeSpace(root, &freeB, &total))
        return true;                                   // desconhecido: tenta mesmo assim
    if (needed + 1024 * 1024 <= freeB)
        return true;
    Fail(j, "Espaço livre insuficiente: precisa de " + FormatBytes(needed) +
            ", só há " + FormatBytes(freeB) + " livres.");
    return false;
}

// ------------------------------------------------------------------ copiar

static bool CopyOneFile(FileJob* j, const Item& it)
{
    void* in = Plat::FileOpenRead(it.src);
    if (!in)
    {
        Fail(j, "Não foi possível abrir " + PathName(it.src) + " para copiar");
        return false;
    }
    void* out = Plat::FileCreate(it.dst);
    if (!out)
    {
        Plat::FileClose(in);
        Fail(j, "Não foi possível criar " + PathName(it.dst));
        return false;
    }
    static const unsigned kBuf = 256 * 1024;
    u8* buf = new u8[kBuf];
    bool ok = true;
    while (ok && !j->cancel)
    {
        int r = Plat::FileRead(in, buf, kBuf);
        if (r < 0)
        {
            Fail(j, "Erro ao ler " + PathName(it.src) + " (unidade removida?)");
            ok = false;
            break;
        }
        if (r == 0) break;
        if (!Plat::FileWrite(out, buf, (unsigned)r))
        {
            Fail(j, "Falha ao gravar " + PathName(it.dst) + " (disco cheio ou unidade removida?)");
            ok = false;
            break;
        }
        j->bytesDone += (u64)r;
    }
    delete[] buf;
    Plat::FileClose(in);
    Plat::FileClose(out);
    if (!ok || j->cancel)
        Plat::DeleteFile(it.dst);          // parcial não fica para trás
    return ok && !j->cancel;
}

// Varre a origem, decide o destino final (nunca sobrescreve) e confere
// o espaço livre. Usado por copiar e por mover entre unidades.
static bool PrepareCopy(FileJob* j, std::vector<Item>& items)
{
    bool changed = false;
    std::string safeName = FatxSafeName(PathName(j->srcPath), &changed);
    bool conflict = false;
    j->dstPath = UniqueDestPath(j->dstDir, safeName, &conflict);
    j->renamed = changed || conflict;

    if (!Scan(j, j->srcPath, j->dstPath, j->srcIsDir, items))
        return false;
    u64 total = 0;
    int files = 0;
    for (size_t i = 0; i < items.size(); ++i)
        if (!items[i].isDir) { total += items[i].size; ++files; }
    j->bytesTotal = total;
    j->filesTotal = files;
    return CheckFreeSpace(j, j->dstDir, total);
}

static bool CopyItems(FileJob* j, const std::vector<Item>& items)
{
    for (size_t i = 0; i < items.size() && !j->cancel; ++i)
    {
        const Item& it = items[i];
        SetCurrent(j, PathName(it.src));
        if (it.isDir)
        {
            if (!Plat::CreateDir(it.dst))
            {
                Fail(j, "Não foi possível criar a pasta " + PathName(it.dst) +
                        " em " + j->dstDir);
                return false;
            }
        }
        else
        {
            if (!CopyOneFile(j, it))
                return false;
            j->filesDone++;
        }
    }
    return !j->cancel;
}

static bool RunCopy(FileJob* j)
{
    if (j->srcIsDir && PathIsInside(j->dstDir, j->srcPath))
    {
        Fail(j, "Não dá para colar uma pasta dentro dela mesma.");
        return false;
    }
    std::vector<Item> items;
    if (!PrepareCopy(j, items))
        return false;
    return CopyItems(j, items);
}

// ------------------------------------------------------------------ excluir

// Apaga a árvore já varrida, de trás para frente. Com ignoreCancel, a
// exclusão vai até o fim depois de começar (mover entre unidades: a
// origem só começa a ser apagada com a cópia pronta e conferida, e
// parar no meio deixaria metade em cada unidade). countProgress=false
// não soma bytes/arquivos de novo (a cópia já contou).
static bool DeleteItems(FileJob* j, const std::vector<Item>& items,
                        bool ignoreCancel, bool countProgress)
{
    for (size_t k = items.size(); k > 0 && (ignoreCancel || !j->cancel); --k)
    {
        const Item& it = items[k - 1];
        SetCurrent(j, PathName(it.src));
        bool ok = it.isDir ? Plat::DeleteDir(it.src) : Plat::DeleteFile(it.src);
        if (!ok)
        {
            j->failed++;
            Fail(j, std::string("Não foi possível excluir ") + PathName(it.src) +
                    (it.isDir ? " (a pasta não ficou vazia?)" : " (em uso ou protegido?)"));
            // continua tentando o resto; o resultado mostra o que falhou
        }
        else if (!it.isDir && countProgress)
        {
            j->filesDone++;
            j->bytesDone += it.size;
        }
    }
    return (ignoreCancel || !j->cancel) && j->failed == 0;
}

static bool ScanTotals(FileJob* j, std::vector<Item>& items)
{
    if (!Scan(j, j->srcPath, std::string(), j->srcIsDir, items))
        return false;
    u64 total = 0;
    int files = 0;
    for (size_t i = 0; i < items.size(); ++i)
        if (!items[i].isDir) { total += items[i].size; ++files; }
    j->bytesTotal = total;
    j->filesTotal = files;
    return true;
}

static bool RunDelete(FileJob* j)
{
    if (IsDriveRoot(j->srcPath))
    {
        Fail(j, "Não é possível excluir a raiz de uma unidade.");
        return false;
    }
    std::vector<Item> items;
    if (!ScanTotals(j, items))
        return false;
    return DeleteItems(j, items, false, true);
}

// ------------------------------------------------------------------ mover

// Confere que cada arquivo copiado existe no destino com o mesmo
// tamanho da origem. Só depois disso a origem pode ser apagada.
static bool VerifyCopied(FileJob* j, const std::vector<Item>& items)
{
    for (size_t i = 0; i < items.size(); ++i)
    {
        const Item& it = items[i];
        if (it.isDir) continue;
        bool isDir = false;
        void* h = Plat::Exists(it.dst, &isDir) && !isDir
                      ? Plat::FileOpenRead(it.dst) : 0;
        u64 size = h ? (u64)Plat::FileSize(h) : 0;
        if (h) Plat::FileClose(h);
        if (!h || size != it.size)
        {
            Fail(j, "A cópia de " + PathName(it.src) + " para " + j->dstDir +
                    " não conferiu. O original foi mantido.");
            return false;
        }
    }
    return true;
}

static bool RunMove(FileJob* j)
{
    if (IsDriveRoot(j->srcPath))
    {
        Fail(j, "Não é possível mover a raiz de uma unidade.");
        return false;
    }
    if (j->srcIsDir && PathIsInside(j->dstDir, j->srcPath))
    {
        Fail(j, "Não dá para mover uma pasta para dentro dela mesma.");
        return false;
    }

    if (SameDrivePath(j->srcPath, j->dstDir))
    {
        // Mesma unidade: renomeia o caminho, sem copiar bytes.
        std::vector<Item> items;
        if (!ScanTotals(j, items))
            return false;
        if (j->cancel) return false;
        bool changed = false;
        std::string safeName = FatxSafeName(PathName(j->srcPath), &changed);
        bool conflict = false;
        j->dstPath = UniqueDestPath(j->dstDir, safeName, &conflict);
        j->renamed = changed || conflict;
        if (PathIsInside(j->dstPath, j->srcPath) &&
            PathIsInside(j->srcPath, j->dstPath))
        {
            // já está nesta pasta com este nome: nada a fazer
            j->bytesDone = j->bytesTotal;
            j->filesDone = j->filesTotal;
            j->moveCopied = true;
            return true;
        }
        SetCurrent(j, PathName(j->srcPath));
        if (!Plat::RenameFile(j->srcPath, j->dstPath))
        {
            Fail(j, "Não foi possível mover " + PathName(j->srcPath) +
                    " para " + j->dstDir + ".");
            return false;
        }
        j->bytesDone = j->bytesTotal;
        j->filesDone = j->filesTotal;
        j->moveCopied = true;
        return true;
    }

    // Outra unidade: copia, confere e só então apaga a origem.
    // Cancelar durante a cópia mantém a origem intacta.
    std::vector<Item> items;
    if (!PrepareCopy(j, items))
        return false;
    if (!CopyItems(j, items))
        return false;
    if (j->cancel) return false;
    if (!VerifyCopied(j, items))
        return false;
    j->moveCopied = true;

    std::vector<Item> srcItems;
    if (!Scan(j, j->srcPath, std::string(), j->srcIsDir, srcItems))
    {
        Fail(j, "Copiado para " + j->dstDir +
                ", mas não foi possível ler a origem para apagá-la.");
        return false;
    }
    if (!DeleteItems(j, srcItems, true, false))
    {
        // a mensagem de exclusão já foi registrada; deixa claro o estado
        Plat::Log("Mover: copiado para %s, origem não apagada por completo",
                  j->dstPath.c_str());
        return false;
    }
    return true;
}

// ------------------------------------------------------------------ thread

static unsigned FileThread(void* arg)
{
    FileJob* j = (FileJob*)arg;
    bool ok = j->op == FILEOP_COPY ? RunCopy(j)
            : j->op == FILEOP_MOVE ? RunMove(j) : RunDelete(j);
    // Mover entre unidades: depois da cópia conferida, a exclusão da
    // origem vai até o fim; um cancelamento tardio não desfaz o mover.
    if (j->cancel && !j->moveCopied) ok = false;
    if (!ok && !j->cancel && FileJob_Error(j).empty())
        Fail(j, j->op == FILEOP_COPY ? "A cópia falhou"
              : j->op == FILEOP_MOVE ? "Não foi possível mover"
                                     : "A exclusão falhou");
    j->success = ok;
    j->endMs = Plat::TickMs();
    j->finished = true;
    return 0;
}

static FileJob* Start(FileOp op, const std::string& src, bool isDir, const std::string& dstDir)
{
    FileJob* j = new FileJob();
    j->op = op;
    j->srcPath = src;
    j->dstDir = dstDir;
    j->srcIsDir = isDir;
    j->bytesDone = j->bytesTotal = 0;
    j->filesDone = j->filesTotal = 0;
    j->cancel = j->finished = false;
    j->startMs = j->endMs = Plat::TickMs();
    j->success = false;
    j->renamed = false;
    j->moveCopied = false;
    j->failed = 0;
    j->mutex = Plat::MutexCreate();
    j->thread = Plat::ThreadStart(FileThread, j);
    return j;
}

FileJob* FileJob_StartCopy(const std::string& src, bool srcIsDir, const std::string& dstDir)
{
    return Start(FILEOP_COPY, src, srcIsDir, dstDir);
}

FileJob* FileJob_StartMove(const std::string& src, bool srcIsDir, const std::string& dstDir)
{
    return Start(FILEOP_MOVE, src, srcIsDir, dstDir);
}

FileJob* FileJob_StartDelete(const std::string& path, bool isDir)
{
    return Start(FILEOP_DELETE, path, isDir, std::string());
}

void FileJob_Free(FileJob* j)
{
    if (!j) return;
    j->cancel = true;
    if (j->thread) Plat::ThreadJoin(j->thread);
    Plat::MutexFree(j->mutex);
    delete j;
}
