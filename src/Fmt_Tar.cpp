// Fmt_Tar.cpp - TAR (ustar, nomes longos GNU, caminhos PAX), .tar.gz/.tgz e .gz
// A listagem lê só os cabeçalhos (no .tgz precisa descomprimir pulando os dados).
#include "Extract.h"
#include "zlib.h"
#include <string.h>
#include <stdlib.h>

// Fonte de bytes: arquivo puro ou fluxo gzip (vários membros)
struct Source
{
    InFile   f;
    bool     gz;
    z_stream zs;
    u8*      inBuf;
    bool     eof;
    ExtractJob* job;
    volatile bool* cancel;   // aponta para o cancel do trabalho (extração ou listagem)
};

enum { kSrcBuf = 128 * 1024 };

static bool Src_Open(Source& s, ExtractJob* j, bool gz)
{
    memset(&s.zs, 0, sizeof(s.zs));
    s.gz = gz; s.eof = false; s.job = j; s.inBuf = 0; s.cancel = &j->cancel;
    if (!InFile_Open(s.f, j->archivePath))
    {
        Job_Fail(j, "%s", s.f.error.empty() ? "Não foi possível abrir o arquivo compactado"
                                            : s.f.error.c_str());
        return false;
    }
    if (gz)
    {
        s.inBuf = new u8[kSrcBuf];
        if (inflateInit2(&s.zs, 16 + MAX_WBITS) != Z_OK) { Job_Fail(j, "Falha ao iniciar o zlib"); return false; }
    }
    return true;
}

static void Src_Close(Source& s)
{
    if (s.gz) inflateEnd(&s.zs);
    delete[] s.inBuf;
    InFile_Close(s.f);
}

// reads exactly n bytes unless the stream ends; returns bytes read, -1 on error
static int Src_Read(Source& s, void* dst, unsigned n)
{
    if (!s.gz)
    {
        int r = InFile_Read(s.f, dst, n);
        s.job->bytesDone = (u64)InFile_Tell(s.f);
        return r;
    }
    s.zs.next_out = (Bytef*)dst;
    s.zs.avail_out = n;
    while (s.zs.avail_out > 0 && !s.eof)
    {
        if (s.cancel && *s.cancel) return -1;
        if (s.zs.avail_in == 0)
        {
            int r = InFile_Read(s.f, s.inBuf, kSrcBuf);
            s.job->bytesDone = (u64)InFile_Tell(s.f);
            if (r <= 0) { s.eof = true; break; }
            s.zs.next_in = s.inBuf; s.zs.avail_in = r;
        }
        int r = inflate(&s.zs, Z_NO_FLUSH);
        if (r == Z_STREAM_END)
        {
            // another gzip member may follow
            if (s.zs.avail_in == 0)
            {
                int k = InFile_Read(s.f, s.inBuf, kSrcBuf);
                if (k <= 0) { s.eof = true; break; }
                s.zs.next_in = s.inBuf; s.zs.avail_in = k;
            }
            if (s.zs.next_in[0] != 0x1F) { s.eof = true; break; }   // trailing junk/padding
            inflateReset(&s.zs);
        }
        else if (r != Z_OK && r != Z_BUF_ERROR)
        {
            Job_Fail(s.job, "Erro de dados no fluxo gzip (arquivo danificado)");
            return -1;
        }
        else if (r == Z_BUF_ERROR && s.zs.avail_in > 0)
        {
            Job_Fail(s.job, "Erro de dados no fluxo gzip");
            return -1;
        }
    }
    return (int)(n - s.zs.avail_out);
}

static bool Src_Skip(Source& s, u64 n, u8* tmp)
{
    if (!s.gz)
    {
        bool ok = InFile_Seek(s.f, InFile_Tell(s.f) + (s64)n);
        s.job->bytesDone = (u64)InFile_Tell(s.f);
        return ok;
    }
    while (n > 0)
    {
        if (s.cancel && *s.cancel) return false;
        unsigned k = (unsigned)(n > kSrcBuf ? kSrcBuf : n);
        if (Src_Read(s, tmp, k) != (int)k) return false;
        n -= k;
    }
    return true;
}

static u64 ParseNumber(const char* p, int len)
{
    if ((u8)p[0] & 0x80)                    // GNU base-256
    {
        u64 v = (u8)p[0] & 0x7F;
        for (int i = 1; i < len; ++i) v = (v << 8) | (u8)p[i];
        return v;
    }
    u64 v = 0;
    for (int i = 0; i < len && p[i]; ++i)
        if (p[i] >= '0' && p[i] <= '7') v = v * 8 + (p[i] - '0');
    return v;
}

static bool ChecksumOk(const u8* h)
{
    u64 stored = ParseNumber((const char*)h + 148, 8);
    unsigned sum = 0;
    for (int i = 0; i < 512; ++i) sum += (i >= 148 && i < 156) ? ' ' : h[i];
    return sum == stored;
}

static std::string Field(const u8* p, int len)
{
    int n = 0;
    while (n < len && p[n]) ++n;
    return std::string((const char*)p, n);
}

bool Extract_Tar(ExtractJob* j, bool gzip)
{
    Source s;
    if (!Src_Open(s, j, gzip)) { Src_Close(s); return false; }
    Job_SetTotals(j, (u64)s.f.fileSize, 0);
    if (!gzip && !Job_CheckSpace(j, (u64)s.f.fileSize)) { Src_Close(s); return false; }

    u8 h[512];
    u8* buf = new u8[kSrcBuf];
    std::string longName;            // do 'L' do GNU ou do 'path' do PAX
    bool ok = true, first = true;

    for (;;)
    {
        if (j->cancel) { ok = false; break; }
        int r = Src_Read(s, h, 512);
        if (r < 0) { ok = false; break; }
        if (r < 512) break;                                   // end of data
        bool zero = true;
        for (int i = 0; i < 512; ++i) if (h[i]) { zero = false; break; }
        if (zero) break;                                      // end-of-archive marker
        if (!ChecksumOk(h))
        {
            Job_Fail(j, first ? "Não é um arquivo TAR" : "Erro de soma de verificação do TAR (arquivo danificado)");
            ok = false; break;
        }
        first = false;

        std::string name = Field(h, 100);
        if (memcmp(h + 257, "ustar", 5) == 0 && h[345])
            name = Field(h + 345, 155) + "/" + name;
        u64 size = ParseNumber((const char*)h + 124, 12);
        char type = (char)h[156];
        u64 pad = (512 - size % 512) % 512;

        if (type == 'L' || type == 'x')                       // long name records
        {
            std::string data;
            u64 left = size;
            while (left > 0)
            {
                unsigned k = (unsigned)(left > kSrcBuf ? kSrcBuf : left);
                if (Src_Read(s, buf, k) != (int)k) { ok = false; break; }
                data.append((const char*)buf, k);
                left -= k;
            }
            if (!ok || !Src_Skip(s, pad, buf)) { Job_Fail(j, "O arquivo compactado está incompleto"); ok = false; break; }
            if (type == 'L')
                longName = data.c_str();
            else
            {
                // PAX: "<len> key=value\n" records
                size_t p = 0;
                while (p < data.size())
                {
                    size_t sp = data.find(' ', p);
                    if (sp == std::string::npos) break;
                    size_t len = (size_t)atoi(data.c_str() + p);
                    if (len == 0 || p + len > data.size()) break;
                    std::string rec = data.substr(sp + 1, p + len - sp - 2);
                    if (rec.compare(0, 5, "path=") == 0) longName = rec.substr(5);
                    p += len;
                }
            }
            continue;
        }
        if (!longName.empty()) { name = longName; longName.clear(); }

        bool isDir = (type == '5') || (!name.empty() && name[name.size() - 1] == '/');
        bool isFile = (type == '0' || type == '\0' || type == '7') && !isDir;

        bool wanted = Job_EntryWanted(j, name);
        std::string outPath;
        if (wanted && (isDir || isFile) && Job_OutputPath(j, name, isDir, outPath) && isFile)
        {
            Job_SetCurrent(j, name);
            OutFile out;
            if (!Out_Open(j, out, outPath)) { ok = false; break; }
            bool progress = j->progressFromInput;
            j->progressFromInput = true;                      // progress = archive bytes read
            u64 left = size;
            while (left > 0 && ok)
            {
                unsigned k = (unsigned)(left > kSrcBuf ? kSrcBuf : left);
                if (Src_Read(s, buf, k) != (int)k) { Job_Fail(j, "O arquivo compactado está incompleto"); ok = false; break; }
                if (!Out_Write(j, out, buf, k)) ok = false;
                left -= k;
            }
            j->progressFromInput = progress;
            if (!Out_Close(j, out, ok) || !ok) { ok = false; break; }
            j->filesDone++;
            if (!Src_Skip(s, pad, buf)) break;
        }
        else
        {
            if (!Job_Error(j).empty()) { ok = false; break; }
            if (wanted && !isDir && !isFile) j->skipped++;    // links, dispositivos
            if (!Src_Skip(s, size + pad, buf)) break;
        }
    }

    delete[] buf;
    Src_Close(s);
    return ok && !j->cancel;
}

bool Extract_Gz(ExtractJob* j)
{
    Source s;
    if (!Src_Open(s, j, true)) { Src_Close(s); return false; }
    Job_SetTotals(j, (u64)s.f.fileSize, 1);

    // gzip trailer holds the uncompressed size (mod 4 GB) - good enough for a space check
    u8 isize[4];
    if (s.f.fileSize > 18 && InFile_Seek(s.f, s.f.fileSize - 4) && InFile_Read(s.f, isize, 4) == 4)
    {
        u32 est = isize[0] | (isize[1] << 8) | (isize[2] << 16) | ((u32)isize[3] << 24);
        if (!Job_CheckSpace(j, est)) { Src_Close(s); return false; }
    }
    InFile_Seek(s.f, 0);

    std::string name = StripArchiveExt(PathName(j->archivePath));
    std::string outPath;
    if (!Job_OutputPath(j, name.empty() ? std::string("arquivo") : name, false, outPath)) { Src_Close(s); return false; }
    Job_SetCurrent(j, name);

    OutFile out;
    bool ok = Out_Open(j, out, outPath);
    u8* buf = new u8[kSrcBuf];
    j->progressFromInput = true;
    while (ok)
    {
        int r = Src_Read(s, buf, kSrcBuf);
        if (r < 0) { ok = false; break; }
        if (r == 0) break;
        if (!Out_Write(j, out, buf, r)) ok = false;
    }
    delete[] buf;
    if (out.h && !Out_Close(j, out, ok)) ok = false;
    if (ok) j->filesDone = 1;
    Src_Close(s);
    return ok && !j->cancel;
}

// ------------------------------------------------------------- listagem

// A listagem reaproveita a Source com um ExtractJob temporário (só para
// progresso/erro); o cancelar vem do ListJob.
static void ListDummyInit(ExtractJob& dummy, ListJob* j)
{
    dummy.archivePath = j->archivePath;
    dummy.type = j->type;
    dummy.bytesDone = dummy.bytesTotal = 0;
    dummy.filesDone = dummy.filesTotal = 0;
    dummy.cancel = dummy.finished = dummy.waitingForInput = false;
    dummy.progressFromInput = true;
    dummy.success = false;
    dummy.skipped = dummy.renamed = 0;
    dummy.startMs = dummy.endMs = 0;
    dummy.mutex = Plat::MutexCreate();
    dummy.thread = 0;
}

bool List_Tar(ListJob* j, bool gzip)
{
    ExtractJob dummy;
    ListDummyInit(dummy, j);
    Source s;
    bool ok = Src_Open(s, &dummy, gzip);
    if (ok)
    {
        s.cancel = &j->cancel;
        u8 h[512];
        u8* buf = new u8[kSrcBuf];
        std::string longName;
        bool first = true;
        for (;;)
        {
            if (j->cancel) { ok = false; break; }
            int r = Src_Read(s, h, 512);
            if (r < 0) { ok = false; break; }
            if (r < 512) break;
            bool zero = true;
            for (int i = 0; i < 512; ++i) if (h[i]) { zero = false; break; }
            if (zero) break;
            if (!ChecksumOk(h))
            {
                j->error = first ? "Não é um arquivo TAR"
                                 : "Erro de soma de verificação do TAR (arquivo danificado)";
                ok = false; break;
            }
            first = false;
            std::string name = Field(h, 100);
            if (memcmp(h + 257, "ustar", 5) == 0 && h[345])
                name = Field(h + 345, 155) + "/" + name;
            u64 size = ParseNumber((const char*)h + 124, 12);
            char type = (char)h[156];
            u64 pad = (512 - size % 512) % 512;

            if (type == 'L' || type == 'x')
            {
                std::string data;
                u64 left = size;
                while (left > 0)
                {
                    unsigned k = left > (u64)kSrcBuf ? (unsigned)kSrcBuf : (unsigned)left;
                    if (Src_Read(s, buf, k) != (int)k) { ok = false; break; }
                    data.append((const char*)buf, k);
                    left -= k;
                }
                if (!ok || !Src_Skip(s, pad, buf)) { ok = false; break; }
                if (type == 'L')
                    longName = data.c_str();
                else
                {
                    size_t p = 0;
                    while (p < data.size())
                    {
                        size_t sp = data.find(' ', p);
                        if (sp == std::string::npos) break;
                        size_t len = (size_t)atoi(data.c_str() + p);
                        if (len == 0 || p + len > data.size()) break;
                        std::string rec = data.substr(sp + 1, p + len - sp - 2);
                        if (rec.compare(0, 5, "path=") == 0) longName = rec.substr(5);
                        p += len;
                    }
                }
                continue;
            }
            if (!longName.empty()) { name = longName; longName.clear(); }

            bool isDir = (type == '5') || (!name.empty() && name[name.size() - 1] == '/');
            bool isFile = (type == '0' || type == '\0' || type == '7') && !isDir;
            if (isDir || isFile)
            {
                ArcEntry e;
                e.name = name;
                e.isDir = isDir;
                e.size = isDir ? 0 : size;
                e.encrypted = false;
                j->entries.push_back(e);
            }
            if (!Src_Skip(s, size + pad, buf)) break;
        }
        delete[] buf;
        if (!ok && j->error.empty() && !j->cancel)
            j->error = Job_Error(&dummy);
    }
    else
        j->error = Job_Error(&dummy);
    Src_Close(s);
    Plat::MutexFree(dummy.mutex);
    return ok && !j->cancel;
}

bool List_Gz(ListJob* j)
{
    InFile f;
    if (!InFile_Open(f, j->archivePath))
    {
        j->error = f.error.empty() ? "Não foi possível abrir o arquivo compactado" : f.error;
        return false;
    }
    u8 hdr[10];
    bool ok = InFile_Read(f, hdr, 10) == 10 && hdr[0] == 0x1F && hdr[1] == 0x8B && hdr[2] == 8;
    std::string name;
    if (ok && (hdr[3] & 0x04))                       // FEXTRA
    {
        u8 x[2];
        ok = InFile_Read(f, x, 2) == 2;
        unsigned xlen = ok ? (x[0] | (x[1] << 8)) : 0;
        ok = ok && InFile_Seek(f, InFile_Tell(f) + xlen);
    }
    if (ok && (hdr[3] & 0x08))                       // FNAME
    {
        char c;
        while (InFile_Read(f, &c, 1) == 1 && c) name += c;
    }
    if (!ok)
    {
        j->error = "Não é um arquivo GZip válido";
        InFile_Close(f);
        return false;
    }
    if (name.empty())
    {
        name = StripArchiveExt(PathName(j->archivePath));
        if (name.empty()) name = "arquivo";
    }
    u64 size = 0;                                    // ISIZE: tamanho mod 4 GB
    u8 isize[4];
    if (f.fileSize > 18 && InFile_Seek(f, f.fileSize - 4) && InFile_Read(f, isize, 4) == 4)
        size = isize[0] | (isize[1] << 8) | (isize[2] << 16) | ((u32)isize[3] << 24);
    InFile_Close(f);

    ArcEntry e;
    e.name = name;
    e.isDir = false;
    e.size = size;
    e.encrypted = false;
    j->entries.push_back(e);
    return true;
}
