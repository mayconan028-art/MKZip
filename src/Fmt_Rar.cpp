// Fmt_Rar.cpp - RAR 1.5 - 5.0 extraction through the UnRAR library (RARLAB).
//
// RAR dividido bruto (v4, "jogo.rar.001"/".002"...): o UnRAR abre pelo nome,
// então a primeira parte é registrada como arquivo virtual e a camada POSIX
// dele serve as partes concatenadas (ver Split.h). RAR multi-volume de
// verdade (.part1.rar) continua como antes, pelo próprio UnRAR.
//
// UnRAR is used in "test" mode: it decodes and checks every file, and hands
// the data to our callback, which writes it with the app's own safe-path and
// FATX-name logic. UnRAR therefore never creates files itself.
//
// Licence note required by the UnRAR licence (third_party/unrar/license.txt):
//   UnRAR source code may be used in any software to handle RAR archives
//   without limitations free of charge, but cannot be used to develop RAR
//   (WinRAR) compatible archiver and to re-create RAR compression algorithm,
//   which is proprietary. Distribution of modified UnRAR source code in
//   separate form or as a part of other software is permitted, provided that
//   full text of this paragraph, starting from "UnRAR source code" words, is
//   included in license, or in documentation if license is not available,
//   and in source code comments of resulting package.

#include "Extract.h"
#include <string.h>

// dll.hpp needs UnRAR's portable type macros; this file must not include xtl.h
#ifndef _UNIX
#define _UNIX
#define SE7EN_DEFINED_UNIX
#endif
#include "dll.hpp"

struct RarCtx
{
    ExtractJob* job;        // extração (0 na listagem)
    ListJob*    listJob;    // listagem (0 na extração)
    OutFile*    out;
    bool        writeError;
    bool        askedPassword;
    int         volume;
};

static std::string WideToUtf8(const wchar_t* w)
{
    std::string s;
    for (; *w; ++w)
    {
        u32 c = (u32)*w;
        if (sizeof(wchar_t) == 2 && c >= 0xD800 && c < 0xDC00 && w[1] >= 0xDC00 && w[1] < 0xE000)
            c = 0x10000 + ((c - 0xD800) << 10) + ((u32)*++w - 0xDC00);
        if (c < 0x80) s += (char)c;
        else if (c < 0x800) { s += (char)(0xC0 | (c >> 6)); s += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { s += (char)(0xE0 | (c >> 12)); s += (char)(0x80 | ((c >> 6) & 63)); s += (char)(0x80 | (c & 63)); }
        else { s += (char)(0xF0 | (c >> 18)); s += (char)(0x80 | ((c >> 12) & 63)); s += (char)(0x80 | ((c >> 6) & 63)); s += (char)(0x80 | (c & 63)); }
    }
    return s;
}

static int CALLBACK RarCallback(UINT msg, LPARAM user, LPARAM p1, LPARAM p2)
{
    RarCtx* ctx = (RarCtx*)user;
    ExtractJob* j = ctx->job;
    volatile bool* cancel = j ? &j->cancel : &ctx->listJob->cancel;
    switch (msg)
    {
    case UCM_PROCESSDATA:
        if (*cancel) return -1;
        if (ctx->out && !Out_Write(j, *ctx->out, (const void*)p1, (unsigned)p2))
        {
            ctx->writeError = !j->cancel;
            return -1;
        }
        if (!ctx->out && j) j->bytesDone += (u64)p2;         // item pulado
        return 1;

    case UCM_NEEDPASSWORDW:
    {
        std::string& password = j ? j->password : ctx->listJob->password;
        if (password.empty())
        {
            ctx->askedPassword = true;
            const char* arcName = PathName(j ? j->archivePath : ctx->listJob->archivePath).c_str();
            // arcName aponta para um temporário; copiar antes de perguntar
            std::string arcCopy = arcName;
            bool asked = j ? Job_AskPassword(j, arcCopy.c_str())
                           : List_AskPassword(ctx->listJob, arcCopy.c_str());
            if (!asked)
                return -1;
        }
        wchar_t* dst = (wchar_t*)p1;
        size_t max = (size_t)p2, i = 0;
        // a senha vem em ASCII do teclado na tela
        for (; i + 1 < max && i < password.size(); ++i) dst[i] = (wchar_t)(u8)password[i];
        dst[i] = 0;
        return 1;
    }

    case UCM_CHANGEVOLUMEW:
        if (p2 == RAR_VOL_ASK)
        {
            std::string missing = "Falta o próximo volume: " + PathName(WideToUtf8((const wchar_t*)p1));
            if (j) Job_Fail(j, "%s", missing.c_str());
            else ctx->listJob->error = missing;
            return -1;
        }
        ctx->volume++;
        return 1;
    }
    return 0;
}

static const char* RarErrorText(int e)
{
    switch (e)
    {
    case ERAR_NO_MEMORY:        return "Memória insuficiente (o arquivo usa um dicionário muito grande)";
    case ERAR_BAD_DATA:         return "Erro de CRC: arquivo danificado ou senha incorreta";
    case ERAR_BAD_ARCHIVE:      return "Não é um arquivo RAR válido";
    case ERAR_UNKNOWN_FORMAT:   return "Formato RAR desconhecido (feito por uma versão mais nova do RAR?)";
    case ERAR_EOPEN:            return "Não foi possível abrir o arquivo ou um dos volumes dele";
    case ERAR_EREAD:            return "Erro de leitura (unidade removida?)";
    case ERAR_MISSING_PASSWORD: return "Este arquivo precisa de senha";
    case ERAR_BAD_PASSWORD:     return "Senha incorreta";
    case ERAR_EREFERENCE:       return "Não foi possível extrair uma referência de arquivo (precisa do arquivo referenciado)";
    default:                    return "A extração do RAR falhou";
    }
}

// RAR5 hard links and "file copies" point at a file extracted earlier
static bool CopyExtracted(ExtractJob* j, const std::string& from, const std::string& to)
{
    void* in = Plat::FileOpenRead(from);
    if (!in) return false;
    OutFile out;
    bool ok = Out_Open(j, out, to);
    char buf[64 * 1024];
    while (ok)
    {
        int r = Plat::FileRead(in, buf, sizeof(buf));
        if (r < 0) ok = false;
        if (r <= 0) break;
        ok = Out_Write(j, out, buf, (unsigned)r);
    }
    Plat::FileClose(in);
    return Out_Close(j, out, ok) && ok;
}

static HANDLE OpenRar(RarCtx& ctx, unsigned mode, const std::string& libPath, int* err)
{
    RAROpenArchiveDataEx od;
    memset(&od, 0, sizeof(od));
    od.ArcName = (char*)libPath.c_str();
    od.OpenMode = mode;
    od.Callback = RarCallback;
    od.UserData = (LPARAM)&ctx;
    HANDLE h = RAROpenArchiveEx(&od);
    *err = od.OpenResult;
    if (h && od.OpenResult != ERAR_SUCCESS) { RARCloseArchive(h); h = 0; }
    return h;
}

static bool RarPassInner(ExtractJob* j, bool* retryPassword, const std::string& libPath)
{
    *retryPassword = false;
    RarCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.job = j;

    // pass 1: list to get totals (headers only, fast even for solid archives)
    int err = 0;
    HANDLE h = OpenRar(ctx, RAR_OM_LIST, libPath, &err);
    if (!h) { Job_Fail(j, "%s", RarErrorText(err)); return false; }
    RARHeaderDataEx hd;
    u64 total = 0;
    int files = 0;
    for (;;)
    {
        memset(&hd, 0, sizeof(hd));
        int r = RARReadHeaderEx(h, &hd);
        if (r == ERAR_END_ARCHIVE) break;
        if (r != ERAR_SUCCESS) { RARCloseArchive(h); Job_Fail(j, "%s", RarErrorText(r)); return false; }
        if (!(hd.Flags & RHDF_DIRECTORY) && !(hd.Flags & RHDF_SPLITBEFORE) &&
            Job_EntryWanted(j, WideToUtf8(hd.FileNameW)))
        {
            total += ((u64)hd.UnpSizeHigh << 32) | hd.UnpSize;
            ++files;
        }
        if (RARProcessFile(h, RAR_SKIP, NULL, NULL) != ERAR_SUCCESS) break;
    }
    RARCloseArchive(h);
    Job_SetTotals(j, total, files);
    if (!Job_CheckSpace(j, total)) return false;

    // pass 2: decode
    ctx.volume = 0;
    h = OpenRar(ctx, RAR_OM_EXTRACT, libPath, &err);
    if (!h) { Job_Fail(j, "%s", RarErrorText(err)); return false; }

    bool ok = true;
    static wchar_t redir[1024];
    while (ok && !j->cancel)
    {
        memset(&hd, 0, sizeof(hd));
        redir[0] = 0;
        hd.RedirName = redir;
        hd.RedirNameSize = 1024;
        int r = RARReadHeaderEx(h, &hd);
        if (r == ERAR_END_ARCHIVE) break;
        if (r != ERAR_SUCCESS) { Job_Fail(j, "%s", RarErrorText(r)); ok = false; break; }

        std::string name = WideToUtf8(hd.FileNameW);
        bool isDir = (hd.Flags & RHDF_DIRECTORY) != 0;
        std::string outPath;
        bool link = hd.RedirType == 4 || hd.RedirType == 5;  // link físico / cópia de arquivo
        bool wanted = Job_EntryWanted(j, name);
        bool want = wanted && (hd.RedirType == 0 || link) && Job_OutputPath(j, name, isDir, outPath);
        if (!Job_Error(j).empty()) { ok = false; break; }
        if (link && want)
        {
            std::string target, src = WideToUtf8(redir);
            bool copied = Job_OutputPath(j, src, false, target) && CopyExtracted(j, target, outPath);
            if (copied) j->filesDone++; else j->skipped++;
            want = false;
        }
        else if (wanted && hd.RedirType != 0) j->skipped++;  // links simbólicos/junções

        if (!want || isDir)
        {
            r = RARProcessFile(h, RAR_SKIP, NULL, NULL);
            if (r != ERAR_SUCCESS) { Job_Fail(j, "%s", RarErrorText(r)); ok = false; }
            continue;
        }

        Job_SetCurrent(j, name);
        OutFile out;
        if (!Out_Open(j, out, outPath)) { ok = false; break; }
        ctx.out = &out;
        ctx.writeError = false;
        r = RARProcessFileW(h, RAR_TEST, NULL, NULL);
        ctx.out = 0;
        bool fileOk = (r == ERAR_SUCCESS) && !ctx.writeError && !j->cancel;
        Out_Close(j, out, fileOk);
        if (fileOk) { j->filesDone++; continue; }

        if (r == ERAR_BAD_PASSWORD && ctx.askedPassword)
        {
            j->password.clear();
            *retryPassword = true;                           // ask again and restart
        }
        else if (!j->cancel && !ctx.writeError)
            Job_Fail(j, "%s: %s", RarErrorText(r), PathName(name).c_str());
        ok = false;
    }
    RARCloseArchive(h);
    return ok && !j->cancel;
}

static bool List_RarInner(ListJob* j, const std::string& libPath)
{
    RarCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.listJob = j;

    int err = 0;
    HANDLE h = OpenRar(ctx, RAR_OM_LIST, libPath, &err);
    if (!h)
    {
        if (j->error.empty()) j->error = RarErrorText(err);
        return false;
    }
    RARHeaderDataEx hd;
    bool ok = true;
    for (;;)
    {
        if (j->cancel) { ok = false; break; }
        memset(&hd, 0, sizeof(hd));
        int r = RARReadHeaderEx(h, &hd);
        if (r == ERAR_END_ARCHIVE) break;
        if (r != ERAR_SUCCESS)
        {
            if (j->error.empty()) j->error = RarErrorText(r);
            ok = false;
            break;
        }
        if (!(hd.Flags & RHDF_SPLITBEFORE))          // continuações de volume não repetem
        {
            ArcEntry e;
            e.name = WideToUtf8(hd.FileNameW);
            e.isDir = (hd.Flags & RHDF_DIRECTORY) != 0;
            e.size = e.isDir ? 0 : (((u64)hd.UnpSizeHigh << 32) | hd.UnpSize);
            e.encrypted = (hd.Flags & RHDF_ENCRYPTED) != 0;
            j->entries.push_back(e);
        }
        if (RARProcessFile(h, RAR_SKIP, NULL, NULL) != ERAR_SUCCESS) break;
    }
    RARCloseArchive(h);
    return ok && !j->cancel;
}

// Resolve o caminho que o UnRAR vai abrir e, se for dividido bruto,
// registra o arquivo virtual concatenado. Devolve o libPath ("" em erro,
// com *error em pt-BR nomeando a parte que falta).
static std::string RarLibPath(const std::string& archivePath, std::string* error,
                              bool* registered)
{
    *registered = false;
    if (SplitPartNumber(PathName(archivePath)) > 0)
    {
        std::string first = SplitFirstPartPath(archivePath);
        std::string libPath = Plat::LibPath(first);
        if (!Split_RegisterVirtual(libPath, first, error)) return std::string();
        *registered = true;
        return libPath;
    }
    return Plat::LibPath(RarFirstVolume(archivePath));
}

static bool RarPass(ExtractJob* j, bool* retryPassword)
{
    std::string error;
    bool registered = false;
    std::string libPath = RarLibPath(j->archivePath, &error, &registered);
    if (libPath.empty())
    {
        *retryPassword = false;
        Job_Fail(j, "%s", error.c_str());
        return false;
    }
    bool ok = RarPassInner(j, retryPassword, libPath);
    if (registered) Split_UnregisterVirtual(libPath);
    return ok;
}

bool List_Rar(ListJob* j)
{
    std::string error;
    bool registered = false;
    std::string libPath = RarLibPath(j->archivePath, &error, &registered);
    if (libPath.empty())
    {
        j->error = error;
        return false;
    }
    bool ok = List_RarInner(j, libPath);
    if (registered) Split_UnregisterVirtual(libPath);
    return ok;
}

bool Extract_Rar(ExtractJob* j)
{
    for (int attempt = 0; attempt < 3; ++attempt)
    {
        bool retry = false;
        j->bytesDone = 0;
        j->filesDone = 0;
        if (RarPass(j, &retry)) return true;
        if (!retry || j->cancel) return false;
    }
    Job_Fail(j, "Senha incorreta");
    return false;
}

#ifdef SE7EN_DEFINED_UNIX
#undef _UNIX
#endif
