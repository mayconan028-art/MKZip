// test_main.cpp - testes da v2 no PC (Platform simulada em diretório
// temporário). Uso: se7en_tests [pasta-das-capturas]
// Sem argumento roda os testes; com argumento também desenha as telas em
// PPM para conferência visual.
#include "App.h"
#include "Sound.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0, g_failures = 0;

#define CHECK(cond) do { \
    ++g_checks; \
    if (!(cond)) { ++g_failures; printf("FALHOU %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

#define CHECK_STR(a, b) do { \
    ++g_checks; \
    std::string _a = (a), _b = (b); \
    if (_a != _b) { ++g_failures; \
        printf("FALHOU %s:%d: \"%.60s\" (%d bytes) != \"%.60s\" (%d bytes)\n", \
               __FILE__, __LINE__, _a.c_str(), (int)_a.size(), _b.c_str(), (int)_b.size()); } \
} while (0)

static bool Exists(const std::string& p)
{
    bool isDir = false;
    return Plat::Exists(p, &isDir);
}

static std::string ReadAll(const std::string& p)
{
    void* h = Plat::FileOpenRead(p);
    if (!h) return std::string();
    std::string s;
    char buf[4096];
    int r;
    while ((r = Plat::FileRead(h, buf, sizeof(buf))) > 0) s.append(buf, r);
    Plat::FileClose(h);
    return s;
}

static void WriteAll(const std::string& p, const std::string& data)
{
    void* h = Plat::FileCreate(p);
    if (h) { Plat::FileWrite(h, data.data(), (unsigned)data.size()); Plat::FileClose(h); }
}

static void MkDirs(const std::string& p)
{
    size_t start = p.find(":\\");
    start = start == std::string::npos ? 0 : start + 2;
    for (size_t i = start; i <= p.size(); ++i)
        if (i == p.size() || p[i] == '\\')
            Plat::CreateDir(p.substr(0, i));
}

// espera um trabalho terminar (com limite, para não travar a suíte)
template <typename Job>
static bool WaitJob(Job* j)
{
    for (int i = 0; i < 3000 && !j->finished; ++i) Plat::SleepMs(10);
    return j->finished;
}

static bool ListSync(const std::string& path, ArcType type, std::vector<ArcEntry>& out,
                     std::string* error = 0)
{
    ListJob* j = List_Start(path, type);
    WaitJob(j);
    out = j->entries;
    if (error) *error = j->error;
    bool ok = j->success;
    List_Free(j);
    return ok;
}

static bool ExtractSync(const std::string& arc, const std::string& outDir, ArcType type,
                        const std::string& only = std::string())
{
    ExtractJob* j = Job_Start(arc, outDir, type, only);
    WaitJob(j);
    bool ok = j->success;
    if (!ok) printf("  extração falhou: %s\n", Job_Error(j).c_str());
    Job_Free(j);
    return ok;
}

static bool ExtractSyncErr(const std::string& arc, const std::string& outDir, ArcType type,
                           const std::string& only, std::string* error)
{
    ExtractJob* j = Job_Start(arc, outDir, type, only);
    WaitJob(j);
    bool ok = j->success;
    if (error) *error = Job_Error(j);
    Job_Free(j);
    return ok;
}

static const ArcEntry* FindEntry(const std::vector<ArcEntry>& v, const std::string& name)
{
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].name == name) return &v[i];
    return 0;
}

static std::string Labels(const std::vector<CtxItem>& v)
{
    std::string s;
    for (size_t i = 0; i < v.size(); ++i)
    {
        if (i) s += "|";
        s += v[i].label;
    }
    return s;
}

// ------------------------------------------------------------------ testes

static void TestMenu()
{
    printf("-- menu Y por tipo de item\n");
    CHECK_STR(Labels(BuildContextMenu(true, true, ARC_NONE, false)),
              "Abrir|Copiar|Renomear|Excluir|Atualizar");
    CHECK_STR(Labels(BuildContextMenu(true, false, ARC_ZIP, false)),
              "Ver conteúdo|Extrair...|Extrair aqui|Testar arquivo|Copiar|Renomear|Excluir|Atualizar");
    CHECK_STR(Labels(BuildContextMenu(true, false, ARC_NONE, true)),
              "Copiar|Colar aqui|Renomear|Excluir|Atualizar");
    CHECK_STR(Labels(BuildContextMenu(false, false, ARC_NONE, true)),
              "Colar aqui|Atualizar");
    CHECK_STR(Labels(BuildContextMenu(false, false, ARC_NONE, false)),
              "Atualizar");
    CHECK_STR(Labels(BuildContextMenu(true, true, ARC_NONE, true)),
              "Abrir|Copiar|Colar aqui|Renomear|Excluir|Atualizar");
    // v3: executar/tocar vêm primeiro
    CHECK_STR(Labels(BuildContextMenu(true, false, ARC_NONE, false, KIND_XEX)),
              "Executar|Copiar|Renomear|Excluir|Atualizar");
    CHECK_STR(Labels(BuildContextMenu(true, false, ARC_NONE, false, KIND_GOD)),
              "Executar|Copiar|Renomear|Excluir|Atualizar");
    CHECK_STR(Labels(BuildContextMenu(true, true, ARC_NONE, false, KIND_GOD)),
              "Executar|Abrir|Copiar|Renomear|Excluir|Atualizar");
    CHECK_STR(Labels(BuildContextMenu(true, false, ARC_NONE, false, KIND_MP3)),
              "Tocar|Copiar|Renomear|Excluir|Atualizar");
    CHECK_STR(Labels(BuildContextMenu(true, false, ARC_NONE, false, KIND_TEXT)),
              "Abrir texto|Copiar|Renomear|Excluir|Atualizar");
    // criar pasta/.txt e recortar: só unidade gravável do Xbox (canWrite)
    CHECK_STR(Labels(BuildContextMenu(true, true, ARC_NONE, false, KIND_OTHER,
                                      false, false, false, true)),
              "Abrir|Copiar|Recortar|Renomear|Excluir|Nova pasta|Novo arquivo de texto|Atualizar");
    CHECK_STR(Labels(BuildContextMenu(true, false, ARC_NONE, true, KIND_OTHER,
                                      false, false, false, true)),
              "Copiar|Recortar|Colar aqui|Renomear|Excluir|Nova pasta|Novo arquivo de texto|Atualizar");
    CHECK_STR(Labels(BuildContextMenu(false, false, ARC_NONE, false, KIND_OTHER,
                                      false, false, false, true)),
              "Nova pasta|Novo arquivo de texto|Atualizar");
    // somente leitura (Disco/Pasta do app) e aba Celular: sem criar/recortar
    CHECK(Labels(BuildContextMenu(true, true, ARC_NONE, false, KIND_OTHER,
                                  false, false, false, false))
              .find("Nova pasta") == std::string::npos);
    CHECK(Labels(BuildContextMenu(true, true, ARC_NONE, false, KIND_OTHER,
                                  true, true, false, true))
              .find("Nova pasta") == std::string::npos);
    CHECK(Labels(BuildContextMenu(true, false, ARC_NONE, false, KIND_OTHER,
                                  false, false, false, false))
              .find("Recortar") == std::string::npos);
    CHECK(Labels(BuildContextMenu(true, false, ARC_NONE, false, KIND_OTHER,
                                  true, true, false, true))
              .find("Recortar") == std::string::npos);
}

static void TestMedia()
{
    printf("-- v3: detectar .xex/.god/.mp3 e ler o cabeçalho GOD\n");
    GodInfo god;
    CHECK(DetectItemKind("default.xex", "Hdd:\\amostras\\jogo\\default.xex", false, 0) == KIND_XEX);
    CHECK(DetectItemKind("DEFAULT.XEX", "Hdd:\\DEFAULT.XEX", false, 0) == KIND_XEX);
    CHECK(DetectItemKind("musica.mp3", "Hdd:\\amostras\\musica.mp3", false, 0) == KIND_MP3);
    CHECK(DetectItemKind("nota.txt", "Hdd:\\nota.txt", false, 0) == KIND_TEXT);
    CHECK(DetectItemKind("default.log", "Hdd:\\default.log", false, 0) == KIND_TEXT);
    CHECK(DetectItemKind("launch.ini", "Hdd:\\launch.ini", false, 0) == KIND_TEXT);
    CHECK(DetectItemKind("config.CFG", "Hdd:\\config.CFG", false, 0) == KIND_TEXT);
    CHECK(DetectItemKind("foto.jpg", "Hdd:\\foto.jpg", false, 0) == KIND_OTHER);
    CHECK(DetectItemKind("pasta", "Hdd:\\pasta", true, 0) == KIND_OTHER);

    const std::string godDir = "Hdd:\\Content\\0000000000000000\\4D530910\\00007000";
    CHECK(DetectItemKind("ABCD1234", godDir + "\\ABCD1234", false, &god) == KIND_GOD);
    CHECK(god.valid);
    CHECK(god.titleId == 0x4D530910);
    CHECK(god.mediaId == 0xABCD1234);
    CHECK(god.contentType == 0x7000);
    CHECK(god.disc == 1 && god.discs == 2);
    CHECK_STR(god.title, "Jogo de Teste");
    CHECK_STR(TitleIdText(god.titleId), "4D530910");

    // pasta do Title ID e pasta 00007000 também executam
    GodInfo fromFolder;
    CHECK(DetectItemKind("4D530910", "Hdd:\\Content\\0000000000000000\\4D530910",
                         true, &fromFolder) == KIND_GOD);
    CHECK_STR(fromFolder.headerPath, godDir + "\\ABCD1234");
    CHECK(DetectItemKind("00007000", godDir, true, &fromFolder) == KIND_GOD);

    // .god com cabeçalho inválido: continua GOD, mas sem dados lidos
    WriteAll("Hdd:\\amostras\\quebrado.god", "isto nao e um container GOD de verdade");
    GodInfo broken;
    CHECK(DetectItemKind("quebrado.god", "Hdd:\\amostras\\quebrado.god", false, &broken) == KIND_GOD);
    CHECK(!broken.valid);

    // arquivo sem extensão e sem irmão .data não vira GOD
    WriteAll("Hdd:\\amostras\\ABCD1234", "solto");
    CHECK(DetectItemKind("ABCD1234", "Hdd:\\amostras\\ABCD1234", false, 0) == KIND_OTHER);

    // ID3 do MP3 de amostra
    if (Exists("Hdd:\\amostras\\musica.mp3"))
    {
        std::string title, artist;
        CHECK(Mp3_ParseId3("Hdd:\\amostras\\musica.mp3", title, artist));
        CHECK_STR(title, "Musica de Teste");
        CHECK_STR(artist, "MKZip");
    }
    else
        printf("  (sem amostra MP3, pulando ID3)\n");
}

static void TestNamesAndPaths()
{
    printf("-- nomes FATX e caminhos\n");
    std::string why;
    CHECK(FatxNameIsValid("jogo.xex", &why));
    CHECK(FatxNameIsValid("Meu Jogo (1) [PT-BR].iso", &why));
    CHECK(FatxNameIsValid(std::string(42, 'a'), &why));
    CHECK(!FatxNameIsValid(std::string(43, 'a'), &why));
    CHECK(!FatxNameIsValid("", &why));
    CHECK(!FatxNameIsValid("a/b.txt", &why));
    CHECK(!FatxNameIsValid("a\\b.txt", &why));
    CHECK(!FatxNameIsValid("nome.", &why));
    CHECK(!FatxNameIsValid(" nome", &why));
    CHECK(!FatxNameIsValid("ação.txt", &why));          // acento não cabe no FATX
    CHECK(!FatxNameIsValid("a:b", &why));
    CHECK(!why.empty());

    CHECK(IsDriveRoot("Hdd:\\"));
    CHECK(IsDriveRoot("Usb0:\\"));
    CHECK(!IsDriveRoot("Hdd:\\Jogos"));
    CHECK(!IsDriveRoot("Hdd:\\Jogos\\"));
    CHECK(PathIsInside("Hdd:\\Jogos\\a", "Hdd:\\Jogos"));
    CHECK(PathIsInside("Hdd:\\jogos", "Hdd:\\Jogos"));
    CHECK(!PathIsInside("Hdd:\\Jogos2", "Hdd:\\Jogos"));
    CHECK(PathIsInside("Hdd:\\Jogos", "Hdd:\\"));
    CHECK_STR(FormatBytes(1536), "1,5 KB");
    CHECK_STR(FormatBytes(500), "500 B");
}

static void TestFont()
{
    printf("-- fonte com acentos\n");
    // glifos Latin-1 têm desenho e avanço
    const char* accented = "áàâãçéêíóôõúüÁÀÂÃÇÉÊÍÓÔÕÚÜ";
    CHECK(Gfx_TextWidth(g_font_body, accented) > 100);
    // UTF-8 e Latin-1 solto medem igual
    CHECK(Gfx_TextWidth(g_font_body, "café") == Gfx_TextWidth(g_font_body, "caf\xE9"));
    CHECK(Gfx_TextWidth(g_font_body, "Extração") > Gfx_TextWidth(g_font_body, "Extra"));
    CHECK(Gfx_TextWidth(g_font_small, CH_ELLIPSIS) > 0);
    CHECK(Gfx_TextWidth(g_font_small, CH_ARROW) > 0);
    CHECK(Gfx_TextWidth(g_font_small, CH_DASH) > 0);
    CHECK(Gfx_TextWidth(g_font_small, CH_DOT) > 0);

    // desenha e confere que há pixels acesos (não é '?'/vazio)
    static u32 px[400 * 60];
    Canvas c;
    Gfx_Init(c, px, 400, 60);
    Gfx_Clear(c, 0xFF000000);
    Gfx_Text(c, g_font_body, 10, 10, "Ação: coração, ônibus, açúcar", 0xFFFFFFFF);
    int lit = 0;
    for (int i = 0; i < 400 * 60; ++i) if (px[i] != 0xFF000000) ++lit;
    CHECK(lit > 500);
}

static void TestListAndExtract()
{
    printf("-- listar e extrair (item único e tudo)\n");
    const std::string A = "Hdd:\\amostras";
    std::vector<ArcEntry> e;
    std::string err;

    CHECK(ListSync(A + "\\teste.zip", ARC_ZIP, e, &err));
    CHECK(e.size() == 4);
    const ArcEntry* ola = FindEntry(e, "pasta/ola.txt");
    CHECK(ola && !ola->isDir && ola->size > 0);
    const ArcEntry* pasta = FindEntry(e, "pasta/");
    CHECK(pasta && pasta->isDir);
    CHECK(FindEntry(e, "outro.txt") != 0);

    MkDirs("Hdd:\\saida\\zip-um");
    CHECK(ExtractSync(A + "\\teste.zip", "Hdd:\\saida\\zip-um", ARC_ZIP, "pasta/ola.txt"));
    CHECK(Exists("Hdd:\\saida\\zip-um\\pasta\\ola.txt"));
    CHECK(!Exists("Hdd:\\saida\\zip-um\\outro.txt"));
    CHECK(ReadAll("Hdd:\\saida\\zip-um\\pasta\\ola.txt").find("extra") != std::string::npos);

    MkDirs("Hdd:\\saida\\zip-pasta");
    CHECK(ExtractSync(A + "\\teste.zip", "Hdd:\\saida\\zip-pasta", ARC_ZIP, "pasta/"));
    CHECK(Exists("Hdd:\\saida\\zip-pasta\\pasta\\sub\\fundo.bin"));
    CHECK(!Exists("Hdd:\\saida\\zip-pasta\\outro.txt"));

    MkDirs("Hdd:\\saida\\zip-tudo");
    CHECK(ExtractSync(A + "\\teste.zip", "Hdd:\\saida\\zip-tudo", ARC_ZIP));
    CHECK(Exists("Hdd:\\saida\\zip-tudo\\outro.txt"));
    CHECK(Exists("Hdd:\\saida\\zip-tudo\\pasta\\sub\\fundo.bin"));

    CHECK(ListSync(A + "\\teste.tar", ARC_TAR, e, &err));
    CHECK(FindEntry(e, "pasta/ola.txt") != 0 && FindEntry(e, "outro.txt") != 0);
    MkDirs("Hdd:\\saida\\tar-um");
    CHECK(ExtractSync(A + "\\teste.tar", "Hdd:\\saida\\tar-um", ARC_TAR, "outro.txt"));
    CHECK(Exists("Hdd:\\saida\\tar-um\\outro.txt"));
    CHECK(!Exists("Hdd:\\saida\\tar-um\\pasta\\ola.txt"));

    CHECK(ListSync(A + "\\teste.tar.gz", ARC_TGZ, e, &err));
    CHECK(FindEntry(e, "pasta/ola.txt") != 0);
    MkDirs("Hdd:\\saida\\tgz-tudo");
    CHECK(ExtractSync(A + "\\teste.tar.gz", "Hdd:\\saida\\tgz-tudo", ARC_TGZ));
    CHECK(Exists("Hdd:\\saida\\tgz-tudo\\pasta\\ola.txt"));

    CHECK(ListSync(A + "\\nota.txt.gz", ARC_GZ, e, &err));
    CHECK(e.size() == 1 && e[0].name == "nota.txt" && e[0].size > 0);
    MkDirs("Hdd:\\saida\\gz");
    CHECK(ExtractSync(A + "\\nota.txt.gz", "Hdd:\\saida\\gz", ARC_GZ, "nota.txt"));
    CHECK(Exists("Hdd:\\saida\\gz\\nota.txt"));

    if (Exists(A + "\\teste.rar"))
    {
        CHECK(ListSync(A + "\\teste.rar", ARC_RAR, e, &err));
        if (!FindEntry(e, "pasta/ola.txt"))
        {
            printf("  RAR: entradas=%d erro=%s\n", (int)e.size(), err.c_str());
            for (size_t i = 0; i < e.size(); ++i)
                printf("    [%s] dir=%d size=%llu\n", e[i].name.c_str(), (int)e[i].isDir,
                       (unsigned long long)e[i].size);
        }
        CHECK(FindEntry(e, "pasta/ola.txt") != 0);
        CHECK(FindEntry(e, "outro.txt") != 0);
        MkDirs("Hdd:\\saida\\rar-um");
        CHECK(ExtractSync(A + "\\teste.rar", "Hdd:\\saida\\rar-um", ARC_RAR, "outro.txt"));
        CHECK(Exists("Hdd:\\saida\\rar-um\\outro.txt"));
        CHECK(!Exists("Hdd:\\saida\\rar-um\\pasta\\ola.txt"));
        MkDirs("Hdd:\\saida\\rar-tudo");
        CHECK(ExtractSync(A + "\\teste.rar", "Hdd:\\saida\\rar-tudo", ARC_RAR));
        CHECK(Exists("Hdd:\\saida\\rar-tudo\\pasta\\ola.txt"));
    }
    else
        printf("  (sem amostra RAR, pulando)\n");

    if (Exists(A + "\\teste.7z"))
    {
        CHECK(ListSync(A + "\\teste.7z", ARC_7Z, e, &err));
        CHECK(!e.empty());
        const ArcEntry* first = 0;
        for (size_t i = 0; i < e.size(); ++i)
            if (!e[i].isDir && e[i].size > 0) { first = &e[i]; break; }
        CHECK(first != 0);
        if (first)
        {
            MkDirs("Hdd:\\saida\\7z-um");
            CHECK(ExtractSync(A + "\\teste.7z", "Hdd:\\saida\\7z-um", ARC_7Z, first->name));
            std::string out = "Hdd:\\saida\\7z-um";
            std::string name = first->name;
            for (size_t i = 0; i < name.size(); ++i) if (name[i] == '/') name[i] = '\\';
            CHECK(Exists(out + "\\" + FatxSafeName(PathName(name), 0)) ||
                  Exists(out + "\\" + name));
        }
    }
    else
        printf("  (sem amostra 7z, pulando)\n");

    if (Exists(A + "\\senha.zip"))
    {
        // listar não pede senha, mas marca o item como protegido
        CHECK(ListSync(A + "\\senha.zip", ARC_ZIP, e, &err));
        CHECK(!e.empty() && e[0].encrypted);
        setenv("SE7EN_PROMPT_ANSWER", "segredo", 1);
        MkDirs("Hdd:\\saida\\senha");
        CHECK(ExtractSync(A + "\\senha.zip", "Hdd:\\saida\\senha", ARC_ZIP));
        unsetenv("SE7EN_PROMPT_ANSWER");
    }

    // arquivo que não é compactado: erro em pt-BR
    WriteAll("Hdd:\\saida\\falso.zip", "isto nao e um zip de verdade, so texto solto aqui");
    CHECK(!ListSync("Hdd:\\saida\\falso.zip", ARC_ZIP, e, &err));
    CHECK(!err.empty());
    printf("  erro esperado: %s\n", err.c_str());
}


static void TestSplit()
{
    printf("-- v4: arquivo dividido bruto (.001/.002/...)\n");

    // detecção pelo nome
    CHECK(DetectArchiveType("jogo.zip.001") == ARC_ZIP);
    CHECK(DetectArchiveType("jogo.7z.002") == ARC_7Z);
    CHECK(DetectArchiveType("jogo.rar.003") == ARC_RAR);
    CHECK(DetectArchiveType("jogo.tar.001") == ARC_TAR);
    CHECK(DetectArchiveType("jogo.tar.gz.002") == ARC_TGZ);
    CHECK(DetectArchiveType("jogo.tgz.001") == ARC_TGZ);
    CHECK(DetectArchiveType("nota.txt.gz.001") == ARC_GZ);
    CHECK(DetectArchiveType("JOGO.ZIP.003") == ARC_ZIP);
    CHECK(DetectArchiveType("filme.mkv.001") == ARC_NONE);
    CHECK(DetectArchiveType("jogo.001") == ARC_NONE);
    CHECK(DetectArchiveType("jogo.zip.000") == ARC_NONE);
    CHECK(DetectArchiveType("jogo.zip") == ARC_ZIP);
    CHECK(SplitPartNumber("jogo.zip.001") == 1);
    CHECK(SplitPartNumber("jogo.zip.002") == 2);
    CHECK(SplitPartNumber("filme.mkv.001") == 0);
    CHECK(SplitPartNumber("jogo.zip") == 0);
    CHECK_STR(StripArchiveExt("jogo.zip.001"), "jogo");
    CHECK_STR(StripArchiveExt("jogo.tar.gz.002"), "jogo");
    CHECK_STR(StripArchiveExt("jogo.part1.rar.001"), "jogo");
    CHECK_STR(StripArchiveExt("teste.zip"), "teste");
    CHECK_STR(SplitFirstPartPath("Hdd:\\pasta\\jogo.zip.003"), "Hdd:\\pasta\\jogo.zip.001");
    CHECK_STR(ArcTypeDescriptionFor(ARC_ZIP, 2), "Arquivo ZIP dividido (parte 2)");
    CHECK_STR(ArcTypeDescriptionFor(ARC_ZIP, 0), "Arquivo ZIP");
    // menu Y do dividido é o mesmo do compactado comum
    CHECK_STR(Labels(BuildContextMenu(true, false, DetectArchiveType("jogo.zip.002"), false)),
              "Ver conteúdo|Extrair...|Extrair aqui|Testar arquivo|Copiar|Renomear|Excluir|Atualizar");

    const std::string D = "Hdd:\\amostras\\dividido";
    std::vector<ArcEntry> e;
    std::string err;

    // leitura concatenada direta: seek global e leitura cruzando a fronteira
    {
        std::string serr;
        SplitSource* src = Split_Open(D + "\\dividido.zip.002", &serr);  // redireciona p/ .001
        CHECK(src != 0);
        if (src)
        {
            std::string whole = ReadAll(D + "\\dividido.zip");
            CHECK(Split_Size(src) == (s64)whole.size());
            CHECK(Split_PartCount(src) == 3);
            char buf[64];
            CHECK(Split_Seek(src, (s64)whole.size() - 22, 0));
            CHECK(Split_Read(src, buf, 4) == 4);
            CHECK(memcmp(buf, "PK\x05\x06", 4) == 0);        // fim do ZIP, na última parte
            CHECK(Split_Seek(src, 40000 - 10, 0));           // fronteira .001/.002
            CHECK(Split_Read(src, buf, 20) == 20);
            CHECK(memcmp(buf, whole.data() + 40000 - 10, 20) == 0);
            CHECK(Split_Seek(src, -4, 2));
            CHECK(Split_Tell(src) == (s64)whole.size() - 4);
            Split_Close(src);
        }
    }

    // ZIP dividido: listar pela .001 e pela .003, extrair tudo e um item.
    // Os cortes caem no meio do deflate e do diretório central.
    CHECK(ListSync(D + "\\dividido.zip.001", ARC_ZIP, e, &err));
    CHECK(e.size() == 4);
    const ArcEntry* grande = FindEntry(e, "grande.bin");
    CHECK(grande && grande->size == 200000);
    CHECK(ListSync(D + "\\dividido.zip.003", ARC_ZIP, e, &err));
    CHECK(e.size() == 4 && FindEntry(e, "pasta/ola.txt") != 0);

    MkDirs("Hdd:\\saida\\ref-zip");
    CHECK(ExtractSync(D + "\\dividido.zip", "Hdd:\\saida\\ref-zip", ARC_ZIP));
    MkDirs("Hdd:\\saida\\div-zip");
    CHECK(ExtractSync(D + "\\dividido.zip.001", "Hdd:\\saida\\div-zip", ARC_ZIP));
    CHECK_STR(ReadAll("Hdd:\\saida\\div-zip\\grande.bin"),
              ReadAll("Hdd:\\saida\\ref-zip\\grande.bin"));
    CHECK(ReadAll("Hdd:\\saida\\div-zip\\pasta\\ola.txt").find("extra") != std::string::npos);
    CHECK(Exists("Hdd:\\saida\\div-zip\\outro.txt"));
    // as partes não são apagadas depois de extrair
    CHECK(Exists(D + "\\dividido.zip.001") && Exists(D + "\\dividido.zip.002") &&
          Exists(D + "\\dividido.zip.003"));

    MkDirs("Hdd:\\saida\\div-zip-um");
    CHECK(ExtractSync(D + "\\dividido.zip.002", "Hdd:\\saida\\div-zip-um", ARC_ZIP,
                      "pasta/ola.txt"));
    CHECK(Exists("Hdd:\\saida\\div-zip-um\\pasta\\ola.txt"));
    CHECK(!Exists("Hdd:\\saida\\div-zip-um\\outro.txt"));

    // v5: leitura ruim transitória no meio do deflate (byte invertido uma
    // vez só, injetado pela Platform de teste) não derruba a extração: o
    // item é tentado de novo reabrindo as partes, e o conteúdo sai igual.
    setenv("SE7EN_TEST_FLIP_ONCE", "dividido.zip.001:20000", 1);
    MkDirs("Hdd:\\saida\\div-zip-retry");
    CHECK(ExtractSync(D + "\\dividido.zip.001", "Hdd:\\saida\\div-zip-retry", ARC_ZIP));
    unsetenv("SE7EN_TEST_FLIP_ONCE");
    CHECK_STR(ReadAll("Hdd:\\saida\\div-zip-retry\\grande.bin"),
              ReadAll("Hdd:\\saida\\ref-zip\\grande.bin"));

    // v6: "Testar arquivo" confere sem extrair e avisa o dano (item e
    // byte); extrair arquivo danificado continua parando com o erro
    // preciso (pedido do Maycon: avisar e pronto, sem pular item).
    {
        std::string whole = ReadAll(D + "\\dividido.zip");
        whole[20000] = (char)(whole[20000] ^ 0xFF);
        WriteAll(D + "\\corrompido.zip", whole);
        ExtractJob* tj = Job_StartTest(D + "\\corrompido.zip", ARC_ZIP);
        WaitJob(tj);
        printf("  teste do corrompido: %s\n", tj->damagedInfo.c_str());
        CHECK(!tj->success);
        CHECK(tj->damaged == 1);
        CHECK(tj->filesDone == 2);   // ola.txt e outro.txt íntegros
        CHECK(tj->damagedInfo.find("grande.bin") != std::string::npos);
        CHECK(tj->damagedInfo.find("bytes") != std::string::npos);
        Job_Free(tj);
        // arquivo íntegro passa no teste, inclusive dividido
        ExtractJob* okj = Job_StartTest(D + "\\dividido.zip.001", ARC_ZIP);
        WaitJob(okj);
        CHECK(okj->success);
        CHECK(okj->damaged == 0);
        CHECK(okj->filesDone == okj->filesTotal);
        Job_Free(okj);
        // extração do danificado para no item, sem parcial para trás
        MkDirs("Hdd:\\saida\\corrompido");
        std::string cerr;
        CHECK(!ExtractSyncErr(D + "\\corrompido.zip", "Hdd:\\saida\\corrompido",
                              ARC_ZIP, "", &cerr));
        CHECK(cerr.find("grande.bin") != std::string::npos);
        CHECK(!Exists("Hdd:\\saida\\corrompido\\grande.bin"));
        CHECK(!Exists("Hdd:\\saida\\corrompido\\outro.txt"));
    }

    // v6: regressão do inflate -5. Item incompressível de 8 MB em
    // deflate nível 1: no retry com pedaços de 16 KiB, uma chamada do
    // inflate enche a saída e consome toda a entrada ao mesmo tempo; o
    // laço antigo chamava inflate com avail_in == 0 e tratava o
    // Z_BUF_ERROR como erro de dados (console, gow1_psp2_SCEA.psarc).
    // O flip transitório força o caminho do retry.
    MkDirs("Hdd:\\saida\\alinhamento");
    CHECK(ExtractSync("Hdd:\\amostras\\alinhamento.zip", "Hdd:\\saida\\alinhamento", ARC_ZIP));
    CHECK(ReadAll("Hdd:\\saida\\alinhamento\\grande.psarc").size() == 8000000);
    setenv("SE7EN_TEST_FLIP_ONCE", "alinhamento.zip:20000", 1);
    MkDirs("Hdd:\\saida\\alinhamento-retry");
    CHECK(ExtractSync("Hdd:\\amostras\\alinhamento.zip", "Hdd:\\saida\\alinhamento-retry", ARC_ZIP));
    unsetenv("SE7EN_TEST_FLIP_ONCE");
    CHECK(ReadAll("Hdd:\\saida\\alinhamento-retry\\grande.psarc").size() == 8000000);
    CHECK(Exists("Hdd:\\saida\\alinhamento-retry\\outro.txt"));

    // TAR dividido
    CHECK(ListSync(D + "\\dividido.tar.001", ARC_TAR, e, &err));
    CHECK(FindEntry(e, "grande.bin") != 0 && FindEntry(e, "outro.txt") != 0);
    MkDirs("Hdd:\\saida\\ref-tar");
    CHECK(ExtractSync(D + "\\dividido.tar", "Hdd:\\saida\\ref-tar", ARC_TAR));
    MkDirs("Hdd:\\saida\\div-tar");
    CHECK(ExtractSync(D + "\\dividido.tar.001", "Hdd:\\saida\\div-tar", ARC_TAR));
    CHECK_STR(ReadAll("Hdd:\\saida\\div-tar\\grande.bin"),
              ReadAll("Hdd:\\saida\\ref-tar\\grande.bin"));
    MkDirs("Hdd:\\saida\\div-tar-um");
    CHECK(ExtractSync(D + "\\dividido.tar.002", "Hdd:\\saida\\div-tar-um", ARC_TAR,
                      "outro.txt"));
    CHECK(Exists("Hdd:\\saida\\div-tar-um\\outro.txt"));
    CHECK(!Exists("Hdd:\\saida\\div-tar-um\\grande.bin"));

    // TAR.GZ dividido
    CHECK(ListSync(D + "\\dividido.tar.gz.001", ARC_TGZ, e, &err));
    CHECK(FindEntry(e, "grande.bin") != 0);
    MkDirs("Hdd:\\saida\\div-tgz-um");
    CHECK(ExtractSync(D + "\\dividido.tar.gz.001", "Hdd:\\saida\\div-tgz-um", ARC_TGZ,
                      "grande.bin"));
    CHECK_STR(ReadAll("Hdd:\\saida\\div-tgz-um\\grande.bin"),
              ReadAll("Hdd:\\saida\\ref-tar\\grande.bin"));

    // GZ dividido (nome gravado no cabeçalho e nome de saída sem .001)
    CHECK(ListSync(D + "\\nota.txt.gz.001", ARC_GZ, e, &err));
    CHECK(e.size() == 1 && e[0].name == "nota.txt" && e[0].size == 50000);
    MkDirs("Hdd:\\saida\\ref-gz");
    CHECK(ExtractSync(D + "\\nota.txt.gz", "Hdd:\\saida\\ref-gz", ARC_GZ));
    MkDirs("Hdd:\\saida\\div-gz");
    CHECK(ExtractSync(D + "\\nota.txt.gz.002", "Hdd:\\saida\\div-gz", ARC_GZ));
    CHECK(Exists("Hdd:\\saida\\div-gz\\nota.txt"));
    CHECK_STR(ReadAll("Hdd:\\saida\\div-gz\\nota.txt"),
              ReadAll("Hdd:\\saida\\ref-gz\\nota.txt"));

    // RAR dividido bruto (o UnRAR lê as partes concatenadas)
    CHECK(ListSync(D + "\\dividido.rar.001", ARC_RAR, e, &err));
    if (!FindEntry(e, "grande.bin"))
        printf("  RAR dividido: entradas=%d erro=%s\n", (int)e.size(), err.c_str());
    CHECK(FindEntry(e, "pasta/ola.txt") != 0 && FindEntry(e, "grande.bin") != 0);
    MkDirs("Hdd:\\saida\\ref-rar");
    CHECK(ExtractSync(D + "\\dividido.rar", "Hdd:\\saida\\ref-rar", ARC_RAR));
    MkDirs("Hdd:\\saida\\div-rar");
    CHECK(ExtractSync(D + "\\dividido.rar.001", "Hdd:\\saida\\div-rar", ARC_RAR));
    CHECK_STR(ReadAll("Hdd:\\saida\\div-rar\\grande.bin"),
              ReadAll("Hdd:\\saida\\ref-rar\\grande.bin"));
    MkDirs("Hdd:\\saida\\div-rar-um");
    CHECK(ExtractSync(D + "\\dividido.rar.002", "Hdd:\\saida\\div-rar-um", ARC_RAR,
                      "outro.txt"));
    CHECK(Exists("Hdd:\\saida\\div-rar-um\\outro.txt"));
    CHECK(!Exists("Hdd:\\saida\\div-rar-um\\grande.bin"));

    // 7z dividido (amostra mínima montada à mão; inteiro confere a amostra)
    CHECK(ListSync(D + "\\dividido.7z", ARC_7Z, e, &err));
    CHECK(FindEntry(e, "grande.bin") != 0);
    CHECK(ListSync(D + "\\dividido.7z.001", ARC_7Z, e, &err));
    CHECK(FindEntry(e, "pasta/ola.txt") != 0 && FindEntry(e, "grande.bin") != 0);
    MkDirs("Hdd:\\saida\\ref-7z");
    CHECK(ExtractSync(D + "\\dividido.7z", "Hdd:\\saida\\ref-7z", ARC_7Z));
    MkDirs("Hdd:\\saida\\div-7z");
    CHECK(ExtractSync(D + "\\dividido.7z.001", "Hdd:\\saida\\div-7z", ARC_7Z));
    CHECK_STR(ReadAll("Hdd:\\saida\\div-7z\\grande.bin"),
              ReadAll("Hdd:\\saida\\ref-7z\\grande.bin"));
    CHECK(ReadAll("Hdd:\\saida\\div-7z\\pasta\\ola.txt").find("extra") != std::string::npos);
    MkDirs("Hdd:\\saida\\div-7z-um");
    CHECK(ExtractSync(D + "\\dividido.7z.002", "Hdd:\\saida\\div-7z-um", ARC_7Z,
                      "grande.bin"));
    CHECK_STR(ReadAll("Hdd:\\saida\\div-7z-um\\grande.bin"),
              ReadAll("Hdd:\\saida\\ref-7z\\grande.bin"));
    CHECK(!Exists("Hdd:\\saida\\div-7z-um\\pasta\\ola.txt"));

    // parte do meio faltando: erro limpo nomeando a parte, sem travar
    CHECK(!ListSync(D + "\\quebrado.zip.001", ARC_ZIP, e, &err));
    CHECK(err.find("quebrado.zip.002") != std::string::npos);
    printf("  erro esperado: %s\n", err.c_str());
    MkDirs("Hdd:\\saida\\quebrado");
    CHECK(!ExtractSyncErr(D + "\\quebrado.zip.003", "Hdd:\\saida\\quebrado", ARC_ZIP,
                          std::string(), &err));
    CHECK(err.find("quebrado.zip.002") != std::string::npos);
    CHECK(!ListSync(D + "\\quebrado.zip.003", ARC_ZIP, e, &err));
    CHECK(err.find("quebrado.zip.002") != std::string::npos);

    // sem a primeira parte
    CHECK(!ListSync(D + "\\semprimeira.zip.002", ARC_ZIP, e, &err));
    CHECK(err.find("semprimeira.zip.001") != std::string::npos);
    printf("  erro esperado: %s\n", err.c_str());

    // cópia interrompida (faltam as últimas, sem lacuna): falha com a dica
    CHECK(!ListSync(D + "\\truncado.zip.001", ARC_ZIP, e, &err));
    CHECK(err.find("partes") != std::string::npos);
    printf("  erro esperado: %s\n", err.c_str());
}

static bool FileJobSync(FileJob* j)
{
    WaitJob(j);
    bool ok = j->success;
    if (!ok && !j->cancel) printf("  trabalho de arquivo falhou: %s\n", FileJob_Error(j).c_str());
    FileJob_Free(j);
    return ok;
}

static void TestCopyDeleteRename()
{
    printf("-- copiar/colar, recortar/colar (mover), excluir, renomear\n");
    MkDirs("Hdd:\\origem\\sub");
    WriteAll("Hdd:\\origem\\a.txt", "conteudo A");
    WriteAll("Hdd:\\origem\\sub\\b.txt", "conteudo B bem maior que o A");
    MkDirs("Hdd:\\destino");

    // colar arquivo
    CHECK(FileJobSync(FileJob_StartCopy("Hdd:\\origem\\a.txt", false, "Hdd:\\destino")));
    CHECK_STR(ReadAll("Hdd:\\destino\\a.txt"), "conteudo A");

    // colar de novo no mesmo lugar: não sobrescreve, vira "a (2).txt"
    WriteAll("Hdd:\\destino\\a.txt", "editado");
    FileJob* j = FileJob_StartCopy("Hdd:\\origem\\a.txt", false, "Hdd:\\destino");
    WaitJob(j);
    CHECK(j->success && j->renamed);
    CHECK_STR(PathName(j->dstPath), "a (2).txt");
    FileJob_Free(j);
    CHECK_STR(ReadAll("Hdd:\\destino\\a.txt"), "editado");
    CHECK_STR(ReadAll("Hdd:\\destino\\a (2).txt"), "conteudo A");

    // colar pasta recursivo
    CHECK(FileJobSync(FileJob_StartCopy("Hdd:\\origem", true, "Hdd:\\destino")));
    CHECK(Exists("Hdd:\\destino\\origem\\sub\\b.txt"));

    // colar pasta dentro dela mesma: recusado
    CHECK(!FileJobSync(FileJob_StartCopy("Hdd:\\origem", true, "Hdd:\\origem\\sub")));
    CHECK(!Exists("Hdd:\\origem\\sub\\origem"));

    // excluir arquivo e pasta recursiva
    CHECK(FileJobSync(FileJob_StartDelete("Hdd:\\destino\\a (2).txt", false)));
    CHECK(!Exists("Hdd:\\destino\\a (2).txt"));
    CHECK(FileJobSync(FileJob_StartDelete("Hdd:\\destino\\origem", true)));
    CHECK(!Exists("Hdd:\\destino\\origem"));

    // nunca a raiz da unidade
    CHECK(!FileJobSync(FileJob_StartDelete("Hdd:\\", true)));
    CHECK(Exists("Hdd:\\origem\\a.txt"));

    // mover na mesma unidade: renomeia, origem some, conteúdo fica
    CHECK(SameDrivePath("Hdd:\\origem\\a.txt", "hdd:\\destino"));
    CHECK(!SameDrivePath("Hdd:\\origem\\a.txt", "Usb0:\\destino"));
    WriteAll("Hdd:\\origem\\mover.txt", "vai mover");
    CHECK(FileJobSync(FileJob_StartMove("Hdd:\\origem\\mover.txt", false,
                                        "Hdd:\\destino")));
    CHECK(!Exists("Hdd:\\origem\\mover.txt"));
    CHECK_STR(ReadAll("Hdd:\\destino\\mover.txt"), "vai mover");

    // mover com colisão: não sobrescreve, vira "mover (2).txt"
    WriteAll("Hdd:\\origem\\mover.txt", "segundo");
    FileJob* jm = FileJob_StartMove("Hdd:\\origem\\mover.txt", false,
                                    "Hdd:\\destino");
    WaitJob(jm);
    CHECK(jm->success && jm->renamed && jm->moveCopied);
    CHECK_STR(PathName(jm->dstPath), "mover (2).txt");
    FileJob_Free(jm);
    CHECK_STR(ReadAll("Hdd:\\destino\\mover.txt"), "vai mover");
    CHECK_STR(ReadAll("Hdd:\\destino\\mover (2).txt"), "segundo");
    CHECK(!Exists("Hdd:\\origem\\mover.txt"));

    // mover pasta inteira na mesma unidade
    MkDirs("Hdd:\\origem\\pacote\\dentro");
    WriteAll("Hdd:\\origem\\pacote\\dentro\\c.txt", "conteudo C");
    CHECK(FileJobSync(FileJob_StartMove("Hdd:\\origem\\pacote", true,
                                        "Hdd:\\destino")));
    CHECK(!Exists("Hdd:\\origem\\pacote"));
    CHECK_STR(ReadAll("Hdd:\\destino\\pacote\\dentro\\c.txt"), "conteudo C");

    // mover pasta para dentro dela mesma e mover a raiz: recusados
    CHECK(!FileJobSync(FileJob_StartMove("Hdd:\\destino\\pacote", true,
                                         "Hdd:\\destino\\pacote\\dentro")));
    CHECK(Exists("Hdd:\\destino\\pacote\\dentro\\c.txt"));
    CHECK(!FileJobSync(FileJob_StartMove("Hdd:\\", true, "Usb0:\\destino")));

    // mover para outra unidade: copia, confere e apaga a origem
    MkDirs("Usb0:\\");
    MkDirs("Usb0:\\destino");
    WriteAll("Hdd:\\origem\\cross.txt", "outra unidade");
    CHECK(FileJobSync(FileJob_StartMove("Hdd:\\origem\\cross.txt", false,
                                        "Usb0:\\destino")));
    CHECK(!Exists("Hdd:\\origem\\cross.txt"));
    CHECK_STR(ReadAll("Usb0:\\destino\\cross.txt"), "outra unidade");

    // mover pasta para outra unidade, com colisão no destino
    MkDirs("Hdd:\\origem\\crossdir");
    WriteAll("Hdd:\\origem\\crossdir\\d.txt", "conteudo D");
    MkDirs("Usb0:\\destino\\crossdir");
    WriteAll("Usb0:\\destino\\crossdir\\d.txt", "ja existia");
    CHECK(FileJobSync(FileJob_StartMove("Hdd:\\origem\\crossdir", true,
                                        "Usb0:\\destino")));
    CHECK(!Exists("Hdd:\\origem\\crossdir"));
    CHECK_STR(ReadAll("Usb0:\\destino\\crossdir\\d.txt"), "ja existia");
    CHECK_STR(ReadAll("Usb0:\\destino\\crossdir (2)\\d.txt"), "conteudo D");

    // cancelar o mover entre unidades: a origem fica intacta
    {
        std::string big(128 * 1024 * 1024, 'x');
        WriteAll("Hdd:\\origem\\grande.bin", big);
        FileJob* jc = FileJob_StartMove("Hdd:\\origem\\grande.bin", false,
                                        "Usb0:\\destino");
        jc->cancel = true;
        WaitJob(jc);
        CHECK(!jc->success && jc->cancel && !jc->moveCopied);
        FileJob_Free(jc);
        CHECK(Exists("Hdd:\\origem\\grande.bin"));
        CHECK(!Exists("Usb0:\\destino\\grande.bin"));
        CHECK(FileJobSync(FileJob_StartDelete("Hdd:\\origem\\grande.bin", false)));
    }
    // limpa o USB simulado para não vazar para os testes seguintes
    CHECK(FileJobSync(FileJob_StartDelete("Usb0:\\destino", true)));
    CHECK(Plat::DeleteDir("Usb0:\\"));

    // renomear: destino existente falha, nome novo funciona
    CHECK(!Plat::RenameFile("Hdd:\\origem\\a.txt", "Hdd:\\origem\\sub"));
    CHECK(Plat::RenameFile("Hdd:\\origem\\a.txt", "Hdd:\\origem\\renomeado.txt"));
    CHECK(Exists("Hdd:\\origem\\renomeado.txt"));
}

// ------------------------------------------------------------------ telas

static unsigned g_now = 1000;
static void Press(unsigned btn)
{
    PadState pad;
    pad.connected = true;
    pad.buttons = btn;
    pad.stickY = 0;
    g_now += 60;
    App_Update(pad, g_now);
    pad.buttons = 0;
    g_now += 60;
    App_Update(pad, g_now);
}

static void Idle(int ms)
{
    PadState pad;
    pad.connected = true;
    pad.buttons = 0;
    pad.stickY = 0;
    for (int t = 0; t < ms; t += 50)
    {
        g_now += 50;
        App_Update(pad, g_now);
        Plat::SleepMs(10);
    }
}

static void Shot(const std::string& dir, const char* name)
{
    static u32 px[SCREEN_W * SCREEN_H];
    Canvas c;
    Gfx_Init(c, px, SCREEN_W, SCREEN_H);
    App_Draw(c);
    std::string path = dir + "/" + name;
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) { printf("  nao deu para gravar %s\n", path.c_str()); return; }
    fprintf(f, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H);
    for (int i = 0; i < SCREEN_W * SCREEN_H; ++i)
    {
        unsigned char rgb[3] = { (unsigned char)(px[i] >> 16), (unsigned char)(px[i] >> 8),
                                 (unsigned char)px[i] };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    printf("  captura: %s\n", path.c_str());
}

static void TestAppFlow(const std::string& shotDir)
{
    printf("-- fluxo do aplicativo (controle simulado)\n");
    App_Init();
    Idle(100);
    CHECK(g_app.mode == MODE_BROWSE);
    if (!shotDir.empty()) Shot(shotDir, "01-navegar.ppm");

    // entra em amostras, seleciona teste.zip
    for (int i = 0; i < 20 && App_Selected() && App_Selected()->name != "amostras"; ++i)
        Press(BTN_DOWN);
    CHECK(App_Selected() && App_Selected()->name == "amostras");
    Press(BTN_A);
    for (int i = 0; i < 20 && App_Selected() && App_Selected()->name != "teste.zip"; ++i)
        Press(BTN_DOWN);
    CHECK(App_Selected() && App_Selected()->name == "teste.zip");
    if (!shotDir.empty()) Shot(shotDir, "02-amostras.ppm");

    // Y abre o menu de opções
    Press(BTN_Y);
    CHECK(g_app.mode == MODE_FILEMENU);
    CHECK(g_app.ctxItems.size() == 11);  // + Testar arquivo, Recortar, Nova pasta, Novo texto
    if (!shotDir.empty()) Shot(shotDir, "03-menu-y.ppm");
    Press(BTN_B);
    CHECK(g_app.mode == MODE_BROWSE);

    // A vê o conteúdo
    Press(BTN_A);
    for (int i = 0; i < 100 && g_app.contentLoading; ++i) Idle(50);
    CHECK(g_app.mode == MODE_CONTENT);
    CHECK(!g_app.contentLoading);
    CHECK(g_app.contentEntries.size() == 4);
    if (!shotDir.empty()) Shot(shotDir, "04-conteudo.ppm");

    // menu do item
    Press(BTN_DOWN);
    Press(BTN_A);
    CHECK(g_app.mode == MODE_CONTENTMENU);
    if (!shotDir.empty()) Shot(shotDir, "05-menu-item.ppm");
    Press(BTN_B);
    Press(BTN_B);
    CHECK(g_app.mode == MODE_BROWSE);

    // X marca/desmarca (seleção múltipla); extrair aqui fica no menu Y
    Press(BTN_X);
    CHECK(g_app.mode == MODE_BROWSE);
    CHECK(g_app.marked.size() == 1);
    if (!shotDir.empty()) Shot(shotDir, "26-selecao.ppm");
    Press(BTN_X);
    CHECK(g_app.marked.empty());
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_EXTRACT_HERE; ++i)
        Press(BTN_DOWN);
    CHECK(g_app.ctxItems[g_app.ctxSel].action == CTX_EXTRACT_HERE);
    Press(BTN_A);
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_EXTRACT && g_app.dialogSel == 1);
    if (!shotDir.empty()) Shot(shotDir, "10-dialogo-extrair.ppm");
    Press(BTN_B);
    Press(BTN_START);
    CHECK(g_app.mode == MODE_MENU);
    if (!shotDir.empty()) Shot(shotDir, "11-menu-start.ppm");
    Press(BTN_DOWN); Press(BTN_DOWN); Press(BTN_A);   // Sobre
    CHECK(g_app.mode == MODE_ABOUT);
    if (!shotDir.empty()) Shot(shotDir, "12-sobre.ppm");
    Press(BTN_B);
    CHECK(g_app.mode == MODE_BROWSE);

    // copiar um arquivo e colar na mesma pasta (vira " (2)")
    for (int i = 0; i < 20 && App_Selected() && App_Selected()->name != "teste.tar"; ++i)
        Press(BTN_DOWN);
    Press(BTN_Y);
    // Copiar é o 4º item (Ver conteúdo, Extrair..., Extrair aqui, Copiar)
    Press(BTN_DOWN); Press(BTN_DOWN); Press(BTN_DOWN);
    Press(BTN_A);
    CHECK(g_app.mode == MODE_BROWSE);
    CHECK_STR(g_app.clipName, "teste.tar");
    Press(BTN_Y);
    CHECK(g_app.ctxItems.size() == 11);       // agora com Colar aqui (+ recortar/criar)
    if (!shotDir.empty()) Shot(shotDir, "06-menu-colar.ppm");
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_PASTE; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    for (int i = 0; i < 100 && g_app.mode == MODE_PROGRESS; ++i) Idle(50);
    CHECK(g_app.mode == MODE_RESULT);
    CHECK(g_app.resultOk);
    if (!shotDir.empty()) Shot(shotDir, "07-resultado-copia.ppm");
    Press(BTN_B);
    CHECK(Exists("Hdd:\\amostras\\teste (2).tar"));

    // excluir a cópia, com confirmação
    for (int i = 0; i < 30 && App_Selected() && App_Selected()->name != "teste (2).tar"; ++i)
        Press(BTN_DOWN);
    CHECK(App_Selected() && App_Selected()->name == "teste (2).tar");
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_DELETE; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_DELETE);
    if (!shotDir.empty()) Shot(shotDir, "08-confirmar-excluir.ppm");
    Press(BTN_B);                              // cancela: nada some
    CHECK(Exists("Hdd:\\amostras\\teste (2).tar"));
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_DELETE; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    Press(BTN_A);                              // confirma
    for (int i = 0; i < 100 && g_app.mode == MODE_PROGRESS; ++i) Idle(50);
    CHECK(g_app.mode == MODE_RESULT && g_app.resultOk);
    Press(BTN_B);
    CHECK(!Exists("Hdd:\\amostras\\teste (2).tar"));

    // renomear com nome inválido (teclado simulado) e depois válido
    for (int i = 0; i < 30 && App_Selected() && App_Selected()->name != "teste.tar"; ++i)
        Press(BTN_DOWN);
    setenv("SE7EN_PROMPT_ANSWER", "nome/com/barra.tar", 1);
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_RENAME; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    for (int i = 0; i < 100 && g_app.renameThread; ++i) Idle(50);
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_MESSAGE);
    Press(BTN_A);
    CHECK(Exists("Hdd:\\amostras\\teste.tar"));

    setenv("SE7EN_PROMPT_ANSWER", "renomeado.tar", 1);
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_RENAME; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    for (int i = 0; i < 100 && g_app.renameThread; ++i) Idle(50);
    unsetenv("SE7EN_PROMPT_ANSWER");
    CHECK(Exists("Hdd:\\amostras\\renomeado.tar"));
    CHECK(!Exists("Hdd:\\amostras\\teste.tar"));
    if (!shotDir.empty()) Shot(shotDir, "09-renomeado.ppm");

    // criar pasta e .txt pelo menu Y (teclado simulado)
    setenv("SE7EN_PROMPT_ANSWER", "criada", 1);
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_NEW_FOLDER; ++i)
        Press(BTN_DOWN);
    CHECK(g_app.ctxItems[g_app.ctxSel].action == CTX_NEW_FOLDER);
    Press(BTN_A);
    for (int i = 0; i < 100 && g_app.createThread; ++i) Idle(50);
    CHECK(Exists("Hdd:\\amostras\\criada"));
    CHECK(App_Selected() && App_Selected()->name == "criada" && App_Selected()->isDir);

    // colisão: criar a mesma pasta de novo avisa e não sobrescreve
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_NEW_FOLDER; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    for (int i = 0; i < 100 && g_app.createThread; ++i) Idle(50);
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_MESSAGE);
    Press(BTN_A);
    CHECK(g_app.mode == MODE_BROWSE);

    // nome inválido não cria nada
    setenv("SE7EN_PROMPT_ANSWER", "nome/com/barra", 1);
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_NEW_FOLDER; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    for (int i = 0; i < 100 && g_app.createThread; ++i) Idle(50);
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_MESSAGE);
    Press(BTN_A);
    CHECK(!Exists("Hdd:\\amostras\\nome"));

    // novo .txt sem extensão ganha .txt e já abre no editor
    setenv("SE7EN_PROMPT_ANSWER", "nota", 1);
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_NEW_TEXT; ++i)
        Press(BTN_DOWN);
    CHECK(g_app.ctxItems[g_app.ctxSel].action == CTX_NEW_TEXT);
    if (!shotDir.empty()) Shot(shotDir, "09b-menu-criar.ppm");
    Press(BTN_A);
    for (int i = 0; i < 100 && g_app.createThread; ++i) Idle(50);
    unsetenv("SE7EN_PROMPT_ANSWER");
    CHECK(Exists("Hdd:\\amostras\\nota.txt"));
    CHECK(g_app.mode == MODE_TEXT);
    CHECK_STR(g_app.textDoc.name, "nota.txt");
    if (!shotDir.empty()) Shot(shotDir, "09c-nota-nova.ppm");
    Press(BTN_B);
    CHECK(g_app.mode == MODE_BROWSE);

    // recortar/colar: mover a nota.txt para a pasta criada/
    for (int i = 0; i < 30 && App_Selected() && App_Selected()->name != "nota.txt"; ++i)
        Press(BTN_DOWN);
    CHECK(App_Selected() && App_Selected()->name == "nota.txt");
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_CUT; ++i)
        Press(BTN_DOWN);
    CHECK(g_app.ctxItems[g_app.ctxSel].action == CTX_CUT);
    if (!shotDir.empty()) Shot(shotDir, "09d-menu-recortar.ppm");
    Press(BTN_A);
    CHECK(g_app.mode == MODE_BROWSE);
    CHECK(g_app.clipCut);
    CHECK_STR(g_app.clipName, "nota.txt");
    // colar aqui na mesma pasta: avisa que já está aqui, nada some
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_PASTE; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_MESSAGE);
    CHECK(g_app.dialogText.find("já está nesta pasta") != std::string::npos);
    Press(BTN_A);
    CHECK(g_app.mode == MODE_BROWSE);
    CHECK(Exists("Hdd:\\amostras\\nota.txt"));
    // entra na pasta criada/ (vazia) e cola aqui: move de verdade
    for (int i = 0; i < 30 && App_Selected() && App_Selected()->name != "criada"; ++i)
        Press(BTN_DOWN);
    CHECK(App_Selected() && App_Selected()->name == "criada");
    Press(BTN_A);
    CHECK(g_app.items.empty());
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_PASTE; ++i)
        Press(BTN_DOWN);
    CHECK(g_app.ctxItems[g_app.ctxSel].action == CTX_PASTE);
    if (!shotDir.empty()) Shot(shotDir, "09e-colar-aqui.ppm");
    Press(BTN_A);
    for (int i = 0; i < 100 && g_app.mode == MODE_PROGRESS; ++i) Idle(50);
    CHECK(g_app.mode == MODE_RESULT);
    CHECK(g_app.resultOk);
    CHECK_STR(g_app.resultTitle, "Movido");
    if (!shotDir.empty()) Shot(shotDir, "09f-resultado-mover.ppm");
    Press(BTN_B);
    CHECK(Exists("Hdd:\\amostras\\criada\\nota.txt"));
    CHECK(!Exists("Hdd:\\amostras\\nota.txt"));
    CHECK(g_app.clipPath.empty() && !g_app.clipCut);
    Press(BTN_B);                                   // volta para amostras/
    CHECK(g_app.mode == MODE_BROWSE);

    // v4: dividido bruto - tocar na .002 abre o conteúdo pela .001
    for (int i = 0; i < 30 && App_Selected() && App_Selected()->name != "dividido"; ++i)
        Press(BTN_DOWN);
    CHECK(App_Selected() && App_Selected()->name == "dividido");
    Press(BTN_A);
    for (int i = 0; i < 60 && App_Selected() && App_Selected()->name != "dividido.zip.002"; ++i)
        Press(BTN_DOWN);
    CHECK(App_Selected() && App_Selected()->name == "dividido.zip.002");
    CHECK(App_Selected()->arc == ARC_ZIP);
    CHECK(App_Selected()->splitPart == 2);
    if (!shotDir.empty()) Shot(shotDir, "16-dividido-lista.ppm");
    Press(BTN_Y);
    CHECK(g_app.mode == MODE_FILEMENU);
    // Ver conteúdo/Extrair.../Extrair aqui/Testar arquivo primeiro (sem
    // Colar aqui: o recortado já foi movido e a transferência limpou)
    CHECK(g_app.ctxItems.size() == 11);
    CHECK_STR(g_app.ctxItems[0].label, "Ver conteúdo");
    CHECK_STR(g_app.ctxItems[1].label, "Extrair...");
    CHECK_STR(g_app.ctxItems[2].label, "Extrair aqui");
    CHECK_STR(g_app.ctxItems[3].label, "Testar arquivo");
    Press(BTN_B);
    Press(BTN_A);                                   // A na .002: conteúdo via .001
    for (int i = 0; i < 100 && g_app.contentLoading; ++i) Idle(50);
    CHECK(g_app.mode == MODE_CONTENT);
    CHECK_STR(g_app.contentItem.name, "dividido.zip.001");
    CHECK(g_app.contentEntries.size() == 4);
    if (!shotDir.empty()) Shot(shotDir, "17-dividido-conteudo.ppm");
    Press(BTN_B);
    CHECK(g_app.mode == MODE_BROWSE);

    // X na .001 marca; extrair aqui pelo Y (destino sem o ".zip.001")
    for (int i = 0; i < 60 && App_Selected() && App_Selected()->name != "dividido.zip.001"; ++i)
        Press(BTN_DOWN);
    Press(BTN_X);
    CHECK(g_app.marked.size() == 1);
    Press(BTN_X);
    CHECK(g_app.marked.empty());
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_EXTRACT_HERE; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_EXTRACT);
    CHECK_STR(g_app.extractItem.name, "dividido.zip.001");
    CHECK(PathName(g_app.extractTarget) == "dividido");
    if (!shotDir.empty()) Shot(shotDir, "18-dividido-extrair.ppm");
    Press(BTN_B);

    // sem a primeira parte: aviso claro, sem abrir conteúdo
    for (int i = 0; i < 60 && App_Selected() && App_Selected()->name != "semprimeira.zip.002"; ++i)
        Press(BTN_DOWN);
    CHECK(App_Selected() && App_Selected()->name == "semprimeira.zip.002");
    Press(BTN_A);
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_MESSAGE);
    CHECK(g_app.dialogText.find("semprimeira.zip.001") != std::string::npos);
    if (!shotDir.empty()) Shot(shotDir, "19-falta-primeira.ppm");
    Press(BTN_A);
    CHECK(g_app.mode == MODE_BROWSE);
    Press(BTN_B);                                   // volta para amostras/

    // v3: tocar o MP3 (no Linux a saída de áudio só conta amostras)
    if (Exists("Hdd:\\amostras\\musica.mp3"))
    {
        for (int i = 0; i < 30 && App_Selected() && App_Selected()->name != "musica.mp3"; ++i)
            Press(BTN_DOWN);
        CHECK(App_Selected() && App_Selected()->name == "musica.mp3");
        CHECK(App_Selected()->kind == KIND_MP3);
        u64 before = Plat::AudioFramesWritten();
        Press(BTN_A);
        CHECK(g_app.mode == MODE_PLAYER);
        if (!shotDir.empty()) Shot(shotDir, "13-player.ppm");
        for (int i = 0; i < 200 && g_app.mode == MODE_PLAYER; ++i) Idle(50);
        CHECK(g_app.mode == MODE_BROWSE);
        CHECK(Plat::AudioFramesWritten() > before);
        printf("  MP3: %llu amostras de áudio entregues\n",
               (unsigned long long)(Plat::AudioFramesWritten() - before));
    }

    // v3: executar o .xex (confirmação; no Linux só registra o caminho)
    for (int i = 0; i < 30 && App_Selected() && App_Selected()->name != "jogo"; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);                                   // entra em jogo/
    CHECK(App_Selected() && App_Selected()->name == "default.xex");
    CHECK(App_Selected()->kind == KIND_XEX);
    Press(BTN_A);
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_LAUNCH);
    if (!shotDir.empty()) Shot(shotDir, "14-executar.ppm");
    Press(BTN_B);                                   // cancela: nada executa
    CHECK(Plat::LastLaunchPath().empty());
    Press(BTN_Y);
    CHECK(g_app.ctxItems.size() > 0 && g_app.ctxItems[0].action == CTX_EXECUTE);
    Press(BTN_A);                                   // Executar -> diálogo
    CHECK(g_app.dialog == DLG_LAUNCH);
    Press(BTN_A);                                   // confirma
    CHECK_STR(Plat::LastLaunchPath(), "Hdd:\\amostras\\jogo\\default.xex");
    Press(BTN_B);                                   // volta de jogo/

    // v3: aba Disco vazia é alcançável e explica que está sem disco
    for (int i = 0; i < 8 && g_app.drive != DRIVE_DISCO; ++i) Press(BTN_RB);
    CHECK(g_app.drive == DRIVE_DISCO);
    CHECK(!g_app.drives[5].available);
    CHECK(g_app.mode == MODE_BROWSE);
    if (!shotDir.empty()) Shot(shotDir, "15-sem-disco.ppm");
    for (int i = 0; i < 8 && g_app.drive != 0; ++i) Press(BTN_LB);
    CHECK(g_app.drive == 0);
    App_Shutdown();
}

// ------------------------------------------------------------------ v7

static CelState SimEstado(int fase, u32 seq, const std::string& msg)
{
    CelState st;
    st.valid = true;
    st.fase = fase;
    st.fabricante = "Xiaomi";
    st.modelo = "POCO X6 Pro 5G";
    st.capacidadeBytes = 476605ull * 1024 * 1024;
    st.livreBytes = 329866ull * 1024 * 1024;
    st.pastaHandle = 0xFFFFFFFFu;
    st.caminho = "";
    st.mensagem = msg;
    st.sequencia = seq;
    CelItem pasta; pasta.handle = 10; pasta.isDir = true; pasta.name = "Download";
    CelItem jogo; jogo.handle = 11; jogo.isDir = false;
    jogo.name = "jogo.zip"; jogo.size = 8233940063ull;
    CelItem musica; musica.handle = 12; musica.isDir = false;
    musica.name = "musica.mp3"; musica.size = 5000000;
    st.itens.push_back(pasta);
    st.itens.push_back(jogo);
    st.itens.push_back(musica);
    st.totalItens = 3;
    return st;
}

// ------------------------------------------------------------------ texto

static void TestText(const std::string& shotDir)
{
    printf("-- texto: abrir, rolar, editar, salvar, acentos, grande\n");
    CHECK(IsTextFileName("a.txt") && IsTextFileName("a.LOG") &&
          IsTextFileName("launch.ini") && IsTextFileName("a.cfg"));
    CHECK(!IsTextFileName("a.zip") && !IsTextFileName("txt"));

    MkDirs("Hdd:\\texto");
    // UTF-8 com acentos e CRLF
    WriteAll("Hdd:\\texto\\nota.txt",
             "Primeira linha com a\xC3\xA7\xC3\xA3o e cora\xC3\xA7\xC3\xA3o\r\n"
             "segunda linha\r\n\r\nquarta linha\r\n");
    TextDoc doc;
    std::string err, backup;
    CHECK(Text_Load("Hdd:\\texto\\nota.txt", doc, err));
    CHECK(doc.encoding == TEXT_UTF8);
    CHECK_STR(doc.newline, "\r\n");
    CHECK(doc.lines.size() == 4);
    CHECK_STR(doc.lines[0], "Primeira linha com a\xC3\xA7\xC3\xA3o e cora\xC3\xA7\xC3\xA3o");
    CHECK_STR(doc.lines[2], "");
    CHECK(!doc.truncated);

    // editar e salvar: backup .bak com o original, CRLF/acentos intactos
    doc.lines[1] = "segunda linha editada \xC3\xA9";
    CHECK(Text_Save(doc, err, &backup));
    CHECK_STR(backup, "Hdd:\\texto\\nota.txt.bak");
    CHECK(ReadAll(backup).find("segunda linha\r\n") != std::string::npos);
    std::string saved = ReadAll("Hdd:\\texto\\nota.txt");
    CHECK(saved.find("segunda linha editada \xC3\xA9\r\n") != std::string::npos);
    CHECK(saved.find("a\xC3\xA7\xC3\xA3o") != std::string::npos);
    // salvar de novo não apaga o primeiro backup: vira " (2).bak"
    doc.lines[1] = "de novo";
    CHECK(Text_Save(doc, err, &backup));
    CHECK_STR(backup, "Hdd:\\texto\\nota.txt (2).bak");
    CHECK(Exists("Hdd:\\texto\\nota.txt.bak"));

    // Latin-1: byte solto vira UTF-8 na tela e volta Latin-1 ao salvar
    WriteAll("Hdd:\\texto\\antigo.ini", "[se\xE7\xE3o]\nchave=caf\xE9\n");
    CHECK(Text_Load("Hdd:\\texto\\antigo.ini", doc, err));
    CHECK(doc.encoding == TEXT_LATIN1);
    CHECK_STR(doc.lines[1], "chave=caf\xC3\xA9");
    doc.lines[1] = "chave=ch\xC3\xA1";
    CHECK(Text_Save(doc, err, &backup));
    CHECK_STR(ReadAll("Hdd:\\texto\\antigo.ini"), "[se\xE7\xE3o]\nchave=ch\xE1\n");

    // UTF-16LE com BOM
    std::string u16 = std::string("\xFF\xFE", 2);
    const char* plain = "oi \xE7\n";
    (void)plain;
    const unsigned short units[] = { 'o', 'i', ' ', 0xE7, '\r', '\n', 'f', 'i', 'm' };
    for (size_t i = 0; i < sizeof(units) / sizeof(units[0]); ++i)
    {
        u16 += (char)(units[i] & 0xFF);
        u16 += (char)(units[i] >> 8);
    }
    WriteAll("Hdd:\\texto\\u16.txt", u16);
    CHECK(Text_Load("Hdd:\\texto\\u16.txt", doc, err));
    CHECK(doc.encoding == TEXT_UTF16LE);
    CHECK_STR(doc.lines[0], "oi \xC3\xA7");
    CHECK_STR(doc.newline, "\r\n");
    CHECK(Text_Save(doc, err, &backup));
    CHECK_STR(ReadAll("Hdd:\\texto\\u16.txt"), u16);

    // falha ao salvar mantém o original: temporário bloqueado por pasta
    WriteAll("Hdd:\\texto\\preso.txt", "original\n");
    MkDirs("Hdd:\\texto\\~7ztmp1.tmp");
    CHECK(Text_Load("Hdd:\\texto\\preso.txt", doc, err));
    doc.lines[0] = "mudou";
    // ~7ztmp1 ocupado (pasta) -> usa o próximo número e salva; para
    // forçar a falha, pasta inexistente:
    TextDoc bad = doc;
    bad.path = "Hdd:\\pasta-que-nao-existe\\preso.txt";
    bad.name = "preso.txt";
    CHECK(!Text_Save(bad, err, &backup));
    CHECK(!err.empty());
    CHECK_STR(ReadAll("Hdd:\\texto\\preso.txt"), "original\n");
    CHECK(Text_Save(doc, err, &backup));
    CHECK_STR(ReadAll("Hdd:\\texto\\preso.txt"), "mudou\n");

    // quebra de linha longa para a largura da tela
    WriteAll("Hdd:\\texto\\longa.txt",
             std::string(300, 'a') + " fim\ncurta\n");
    CHECK(Text_Load("Hdd:\\texto\\longa.txt", doc, err));
    std::vector<TextDisplayLine> disp = Text_Wrap(doc, Ui_TextWidth());
    CHECK(disp.size() > 3);
    CHECK(disp[0].logical == 0 && disp[0].first);
    CHECK(disp[disp.size() - 1].logical == 1);
    for (size_t i = 0; i < disp.size(); ++i)
        CHECK(Gfx_TextWidth(g_font_body, disp[i].text.c_str()) <= Ui_TextWidth());
    CHECK(Text_LineChars(doc.lines[0]) == 304);

    // arquivo grande: abre truncado, só leitura, salvar é recusado
    {
        std::string big;
        big.reserve(TEXT_MAX_BYTES + 1024);
        while (big.size() <= (size_t)TEXT_MAX_BYTES)
            big += "linha de enchimento para passar de oito mega\n";
        WriteAll("Hdd:\\texto\\grande.log", big);
        CHECK(Text_Load("Hdd:\\texto\\grande.log", doc, err));
        CHECK(doc.truncated);
        CHECK(doc.fileSize > (u64)TEXT_MAX_BYTES);
        CHECK(!doc.lines.empty());
        CHECK(!Text_Save(doc, err, &backup));
        CHECK_STR(ReadAll("Hdd:\\texto\\grande.log").substr(0, 5), "linha");
    }

    // fluxo na tela: A abre, rola, Y edita a linha, START salva
    WriteAll("Hdd:\\texto\\fluxo.txt",
             "linha um\nlinha dois\nlinha tr\xC3\xAAs\n");
    App_Init();
    Idle(100);
    for (int i = 0; i < 40 && App_Selected() && App_Selected()->name != "texto"; ++i)
        Press(BTN_DOWN);
    CHECK(App_Selected() && App_Selected()->name == "texto");
    Press(BTN_A);
    for (int i = 0; i < 40 && App_Selected() && App_Selected()->name != "fluxo.txt"; ++i)
        Press(BTN_DOWN);
    CHECK(App_Selected() && App_Selected()->kind == KIND_TEXT);
    Press(BTN_A);
    CHECK(g_app.mode == MODE_TEXT);
    CHECK(g_app.textDoc.lines.size() == 3);
    if (!shotDir.empty()) Shot(shotDir, "23-texto.ppm");
    Press(BTN_DOWN);
    CHECK(g_app.textSel == 1);
    setenv("SE7EN_PROMPT_ANSWER", "linha dois editada", 1);
    Press(BTN_Y);
    for (int i = 0; i < 100 && g_app.textEditThread; ++i) Idle(50);
    unsetenv("SE7EN_PROMPT_ANSWER");
    CHECK(g_app.mode == MODE_TEXT);
    CHECK(g_app.textDirty);
    CHECK_STR(g_app.textDoc.lines[1], "linha dois editada");
    if (!shotDir.empty()) Shot(shotDir, "24-texto-editado.ppm");
    // B com alteração pergunta; B continua editando
    Press(BTN_B);
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_TEXT_EXIT);
    if (!shotDir.empty()) Shot(shotDir, "25-texto-sair.ppm");
    Press(BTN_B);
    CHECK(g_app.mode == MODE_TEXT);
    // X insere linha nova abaixo
    setenv("SE7EN_PROMPT_ANSWER", "linha nova", 1);
    Press(BTN_X);
    for (int i = 0; i < 100 && g_app.textEditThread; ++i) Idle(50);
    unsetenv("SE7EN_PROMPT_ANSWER");
    CHECK(g_app.textDoc.lines.size() == 4);
    CHECK_STR(g_app.textDoc.lines[2], "linha nova");
    // START salva com confirmação e backup
    Press(BTN_START);
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_TEXT_SAVE);
    Press(BTN_A);
    CHECK(g_app.mode == MODE_TEXT);
    CHECK(!g_app.textDirty);
    CHECK(Exists("Hdd:\\texto\\fluxo.txt.bak"));
    std::string fluxo = ReadAll("Hdd:\\texto\\fluxo.txt");
    CHECK(fluxo.find("linha dois editada\nlinha nova\n") != std::string::npos);
    CHECK(fluxo.find("tr\xC3\xAAs") != std::string::npos);
    Press(BTN_B);
    CHECK(g_app.mode == MODE_BROWSE);
    App_Shutdown();
}

static void TestCelular(const std::string& shotDir)
{
    printf("-- v7: aba Celular (plugin simulado), destino, enviar, log\n");
    CHECK_STR(APP_AUTHOR, "Maycon Antonio");
    CHECK_STR(APP_INSTAGRAM, "@mayc028");
    CHECK(App_MenuCount() == 4);
    CHECK_STR(App_MenuItem(0), "Procurar unidades de novo");
    CHECK(std::string(App_MenuItem(1)).find("Sons da interface") == 0);
    CHECK_STR(App_MenuItem(2), "Sobre o MKZip");
    CHECK_STR(App_MenuItem(3), "Sair para a Dash");
    // destino lembrado em USB ausente cai para o HD; HD válido fica
    MkDirs("Hdd:\\");
    g_app.drives[0].available = true;
    g_app.drives[1].available = false;
    g_app.xboxPath = "Usb0:\\Jogos";
    CHECK_STR(App_CelCopyDest(), "Hdd:\\Downloads");
    g_app.xboxPath = "Hdd:\\";
    CHECK_STR(App_CelCopyDest(), "Hdd:\\");
    g_app.xboxPath = "Hdd:\\pasta-que-nao-existe";
    CHECK_STR(App_CelCopyDest(), "Hdd:\\Downloads");
    CHECK_STR(Labels(BuildContextMenu(true, false, ARC_ZIP, false, KIND_OTHER, true, true)),
              "Copiar para o Xbox...|Atualizar");
    CHECK_STR(Labels(BuildContextMenu(true, true, ARC_NONE, false, KIND_OTHER, true, true, true)),
              "Enviar para esta pasta|Abrir|Atualizar");
    CHECK(Labels(BuildContextMenu(true, false, ARC_NONE, false, KIND_OTHER, false, true))
              .find("Enviar para o celular") != std::string::npos);

    MkDirs("Hdd:\\CelularUSB\\copia");
    WriteAll("Hdd:\\CelularUSB\\log.txt", "log velho");
    WriteAll("Hdd:\\CelularUSB\\estado.bin", "velho");
    WriteAll("Hdd:\\CelularUSB\\copia\\jogo.txt", "do usuario");
    MkDirs("Game:\\");
    WriteAll("Hdd:\\enviar.txt", "conteudo para enviar");
    CelState st = SimEstado(CEL_PRONTO, 100, "Celular pronto");
    CHECK(Celular_SimulateState(st));

    App_Init();
    Idle(100);
    for (int i = 0; i < 10 && g_app.drive != DRIVE_CELULAR; ++i) Press(BTN_RB);
    CHECK(g_app.drive == DRIVE_CELULAR);
    Idle(300);
    CHECK(g_app.items.size() == 3);
    CHECK_STR(g_app.path, "Celular:\\");
    CHECK(g_app.drives[DRIVE_CELULAR].totalBytes > 0);
    if (!shotDir.empty()) Shot(shotDir, "20-celular.ppm");

    // copiar jogo.zip (>4 GB) para a pasta atual do Xbox
    for (int i = 0; i < 10 && App_Selected() && App_Selected()->name != "jogo.zip"; ++i)
        Press(BTN_DOWN);
    CHECK(App_Selected() && App_Selected()->size == 8233940063ull);
    Press(BTN_A);
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_CEL_COPY);
    if (!shotDir.empty()) Shot(shotDir, "21-celular-copiar.ppm");
    Press(BTN_A);   // destino lembrado (raiz do HD neste teste)
    CHECK(g_app.mode == MODE_PROGRESS);
    CHECK(g_app.celOpActive);
    CelPedidoLido ped;
    CHECK(Celular_ReadPedido(ped));
    CHECK(ped.comando == 3);
    CHECK(ped.handle == 11);
    CHECK(ped.tamanho == 8233940063ull);
    CHECK_STR(ped.nome, "jogo.zip");
    CHECK_STR(ped.caminho, "Hdd:\\");

    st = SimEstado(CEL_COPIANDO, 101, "");
    st.pedidoConfirmado = ped.sequencia;
    st.copiaNome = "jogo.zip";
    st.copiaFeito = 4000000000ull;
    st.copiaTotal = 8233940063ull;
    CHECK(Celular_SimulateState(st));
    Idle(300);
    CHECK(g_app.mode == MODE_PROGRESS);
    if (!shotDir.empty()) Shot(shotDir, "22-celular-progresso.ppm");

    st = SimEstado(CEL_PRONTO, 102, "jogo.zip copiado para Hdd:\\ (em partes .001, .002...).");
    st.pedidoConfirmado = ped.sequencia;
    st.copiaNome = "jogo.zip";
    st.copiaTotal = 8233940063ull;
    st.copiaFeito = st.copiaTotal;
    CHECK(Celular_SimulateState(st));
    Idle(300);
    CHECK(g_app.mode == MODE_RESULT);
    CHECK(g_app.resultOk);
    Press(BTN_B);

    // enviar um arquivo do Xbox para a raiz do celular
    for (int i = 0; i < 10 && g_app.drive != 0; ++i) Press(BTN_LB);
    CHECK(g_app.drive == 0);
    for (int i = 0; i < 40 && App_Selected() && App_Selected()->name != "enviar.txt"; ++i)
        Press(BTN_DOWN);
    CHECK(App_Selected() && App_Selected()->name == "enviar.txt");
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_CEL_SEND; ++i)
        Press(BTN_DOWN);
    CHECK(g_app.ctxItems[g_app.ctxSel].action == CTX_CEL_SEND);
    Press(BTN_A);
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_CEL_SEND);
    Press(BTN_A);
    CHECK(g_app.celOpActive && g_app.celOpSend);
    CHECK(Celular_ReadPedido(ped));
    CHECK(ped.comando == 5);
    CHECK(ped.handle == 0xFFFFFFFFu);
    CHECK_STR(ped.nome, "enviar.txt");
    CHECK_STR(ped.caminho, "Hdd:\\enviar.txt");

    st = SimEstado(CEL_PRONTO, 103, "enviar.txt enviado para o celular.");
    st.pedidoConfirmado = ped.sequencia;
    st.copiaNome = "enviar.txt";
    st.copiaTotal = st.copiaFeito = 20;
    CHECK(Celular_SimulateState(st));
    Idle(300);
    CHECK(g_app.mode == MODE_RESULT);
    CHECK(g_app.resultOk);
    Press(BTN_B);
    CHECK(Exists("Hdd:\\enviar.txt"));   // origem nunca apagada

    // lote do celular: marca jogo.zip + musica.mp3 com X e copia os dois
    for (int i = 0; i < 10 && g_app.drive != DRIVE_CELULAR; ++i) Press(BTN_RB);
    CHECK(g_app.drive == DRIVE_CELULAR);
    Idle(300);
    for (int i = 0; i < 10 && App_Selected() && App_Selected()->name != "jogo.zip"; ++i)
        Press(BTN_DOWN);
    Press(BTN_X);
    Press(BTN_DOWN);
    CHECK(App_Selected() && App_Selected()->name == "musica.mp3");
    Press(BTN_X);
    CHECK(g_app.marked.size() == 2);
    if (!shotDir.empty()) Shot(shotDir, "31-celular-selecao.ppm");
    Press(BTN_Y);
    CHECK(g_app.ctxItems.size() > 0 && g_app.ctxItems[0].action == CTX_CEL_COPY);
    CHECK_STR(g_app.ctxItems[0].label, "Copiar 2 itens para o Xbox...");
    Press(BTN_A);
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_CEL_COPY);
    if (!shotDir.empty()) Shot(shotDir, "32-celular-lote-dialogo.ppm");
    Press(BTN_A);   // destino lembrado
    CHECK(g_app.mode == MODE_PROGRESS);
    CHECK(g_app.batchKind == 4);
    CHECK(Celular_ReadPedido(ped));
    CHECK(ped.handle == 11);            // jogo.zip primeiro
    st = SimEstado(CEL_COPIANDO, 104, "");
    st.pedidoConfirmado = ped.sequencia;
    st.copiaNome = "jogo.zip";
    st.copiaFeito = 4000000000ull;
    st.copiaTotal = 8233940063ull;
    CHECK(Celular_SimulateState(st));
    Idle(300);
    CHECK(g_app.mode == MODE_PROGRESS);
    if (!shotDir.empty()) Shot(shotDir, "33-progresso-tempo.ppm");
    st = SimEstado(CEL_PRONTO, 105, "jogo.zip copiado.");
    st.pedidoConfirmado = ped.sequencia;
    st.copiaNome = "jogo.zip";
    st.copiaTotal = st.copiaFeito = 8233940063ull;
    CHECK(Celular_SimulateState(st));
    Idle(300);
    // terminou o 1º: o lote pede o 2º sozinho
    CHECK(g_app.mode == MODE_PROGRESS);
    CHECK(Celular_ReadPedido(ped));
    CHECK(ped.handle == 12);            // musica.mp3
    st = SimEstado(CEL_PRONTO, 106, "musica.mp3 copiado.");
    st.pedidoConfirmado = ped.sequencia;
    st.copiaNome = "musica.mp3";
    st.copiaTotal = st.copiaFeito = 5000000;
    CHECK(Celular_SimulateState(st));
    Idle(300);
    CHECK(g_app.mode == MODE_RESULT);
    CHECK(g_app.resultOk);
    CHECK(g_app.resultText.find("2 de 2 itens") != std::string::npos);
    CHECK(g_app.resultText.find("Tempo total:") != std::string::npos);
    if (!shotDir.empty()) Shot(shotDir, "34-celular-lote-resultado.ppm");
    Press(BTN_B);
    CHECK(g_app.marked.empty());

    // log só na pasta do próprio app (módulo simulado em
    // Hdd:\OndeEuQuiser\MeuMKZip): nada na pasta navegada/destino
    // (raiz do HD aqui), nada em game:, nada na antiga pasta fixa
    CHECK_STR(Log_Path(), "Hdd:\\OndeEuQuiser\\MeuMKZip\\MKZip.log");
    CHECK(Exists("Hdd:\\OndeEuQuiser\\MeuMKZip\\MKZip.log"));
    CHECK(!Exists("Hdd:\\MKZip.log"));
    CHECK(!Exists("Game:\\MKZip.log"));
    CHECK(!Exists("Hdd:\\Apps\\MKZip\\MKZip.log"));
    {
        std::string log = ReadAll(Log_Path());
        CHECK(log.find("copiar do celular") != std::string::npos);
        CHECK(log.find("enviar para o celular") != std::string::npos);
        CHECK(log.find("MB/s") != std::string::npos);
        CHECK(log.find("resultado: ok") != std::string::npos);
    }
    CHECK(!Exists("Hdd:\\CelularUSB\\MKZip.log"));
    CHECK(!Exists("Hdd:\\CelularUSB\\log.txt"));
    CHECK(!Exists("Hdd:\\CelularUSB\\estado.bin"));
    CHECK(Exists("Hdd:\\CelularUSB\\copia\\jogo.txt"));  // do usuário: preservado
    CHECK(Exists("Hdd:\\Apps\\MKZip\\dados\\estado.bin"));  // mailbox novo
    CHECK(g_app.resultText.find("Tempo total:") != std::string::npos);
    App_Shutdown();
}


// ------------------------------------------------- tempo + seleção (X)
static void TestSelectionTime(const std::string& shotDir)
{
    printf("-- tempo na tela, seleção com X, lote, log na pasta do app\n");
    CHECK_STR(App_FormatElapsed(0), "00:00");
    CHECK_STR(App_FormatElapsed(65000), "01:05");
    CHECK_STR(App_FormatElapsed(843000), "14:03");
    CHECK_STR(App_FormatElapsed(3723000), "1:02:03");
    CHECK_STR(App_FormatDuration(12000), "12s");
    CHECK_STR(App_FormatDuration(843000), "14min 03s");
    CHECK_STR(App_FormatDuration(3723000), "1h 02min 03s");
    CHECK_STR(Labels(BuildContextMenu(true, false, ARC_NONE, false, KIND_OTHER,
                                      false, true, false, true, 3)),
              "Copiar 3 itens|Recortar 3 itens|Enviar 3 itens para o celular|Excluir 3 itens|Atualizar");
    CHECK_STR(Labels(BuildContextMenu(true, false, ARC_NONE, false, KIND_OTHER,
                                      true, true, false, false, 2)),
              "Copiar 2 itens para o Xbox...|Atualizar");

    MkDirs("Hdd:\\lote\\destino");
    WriteAll("Hdd:\\lote\\a.txt", "aaa");
    WriteAll("Hdd:\\lote\\b.txt", "bbbb");
    WriteAll("Hdd:\\lote\\c.txt", "ccccc");
    MkDirs("Game:\\");
    WriteAll("Game:\\MKZip.log", "log antigo do usuario\n");

    App_Init();
    Idle(100);
    for (int i = 0; i < 40 && App_Selected() && App_Selected()->name != "lote"; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    // marca a e b com X, B limpa, marca de novo
    for (int i = 0; i < 20 && App_Selected() && App_Selected()->name != "a.txt"; ++i)
        Press(BTN_DOWN);
    Press(BTN_X);
    Press(BTN_DOWN);
    CHECK(App_Selected() && App_Selected()->name == "b.txt");
    Press(BTN_X);
    CHECK(g_app.marked.size() == 2);
    if (!shotDir.empty()) Shot(shotDir, "27-selecao-lote.ppm");
    Press(BTN_B);
    CHECK(g_app.marked.empty());
    CHECK(g_app.mode == MODE_BROWSE);
    Press(BTN_X);                       // b de novo
    Press(BTN_UP);
    Press(BTN_X);                       // a
    CHECK(g_app.marked.size() == 2);
    // Y: copiar 2 itens
    Press(BTN_Y);
    CHECK(g_app.ctxItems.size() > 0 && g_app.ctxItems[0].action == CTX_COPY);
    CHECK_STR(g_app.ctxItems[0].label, "Copiar 2 itens");
    if (!shotDir.empty()) Shot(shotDir, "28-menu-lote.ppm");
    Press(BTN_A);
    CHECK(g_app.clipItems.size() == 2);
    CHECK(g_app.marked.empty());
    // cola na pasta destino (lote)
    for (int i = 0; i < 20 && App_Selected() && App_Selected()->name != "destino"; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_PASTE; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    for (int i = 0; i < 200 && g_app.mode == MODE_PROGRESS; ++i) Idle(50);
    CHECK(g_app.mode == MODE_RESULT);
    CHECK(g_app.resultOk);
    CHECK(g_app.resultText.find("2 de 2 itens") != std::string::npos);
    CHECK(g_app.resultText.find("Tempo total:") != std::string::npos);
    if (!shotDir.empty()) Shot(shotDir, "29-resultado-tempo.ppm");
    Press(BTN_B);
    CHECK(Exists("Hdd:\\lote\\destino\\a.txt"));
    CHECK(Exists("Hdd:\\lote\\destino\\b.txt"));
    CHECK(Exists("Hdd:\\lote\\a.txt"));  // copiar não apaga origem
    Press(BTN_B);                       // volta para lote/
    // excluir os dois marcados, com confirmação
    for (int i = 0; i < 20 && App_Selected() && App_Selected()->name != "a.txt"; ++i)
        Press(BTN_DOWN);
    Press(BTN_X);
    Press(BTN_DOWN);
    Press(BTN_X);
    CHECK(g_app.marked.size() == 2);
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_DELETE; ++i)
        Press(BTN_DOWN);
    CHECK_STR(g_app.ctxItems[g_app.ctxSel].label, "Excluir 2 itens");
    Press(BTN_A);
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_DELETE);
    if (!shotDir.empty()) Shot(shotDir, "30-excluir-lote.ppm");
    Press(BTN_A);
    for (int i = 0; i < 200 && g_app.mode == MODE_PROGRESS; ++i) Idle(50);
    CHECK(g_app.mode == MODE_RESULT && g_app.resultOk);
    Press(BTN_B);
    CHECK(!Exists("Hdd:\\lote\\a.txt"));
    CHECK(!Exists("Hdd:\\lote\\b.txt"));
    CHECK(Exists("Hdd:\\lote\\destino\\a.txt"));
    // recortar c.txt e mover para destino/
    for (int i = 0; i < 20 && App_Selected() && App_Selected()->name != "c.txt"; ++i)
        Press(BTN_DOWN);
    Press(BTN_X);
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_CUT; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    CHECK(g_app.clipCut && g_app.clipItems.size() == 1);
    for (int i = 0; i < 20 && App_Selected() && App_Selected()->name != "destino"; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_PASTE; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    for (int i = 0; i < 200 && g_app.mode == MODE_PROGRESS; ++i) Idle(50);
    CHECK(g_app.mode == MODE_RESULT && g_app.resultOk);
    Press(BTN_B);
    CHECK(Exists("Hdd:\\lote\\destino\\c.txt"));
    CHECK(!Exists("Hdd:\\lote\\c.txt"));
    CHECK(g_app.clipItems.empty());
    // log só na pasta do app: o antigo em game: fica intacto, nada
    // na pasta navegada (lote/destino), na raiz nem na pasta fixa
    CHECK_STR(ReadAll("Game:\\MKZip.log"), "log antigo do usuario\n");
    CHECK(!Exists("Hdd:\\Apps\\MKZip\\MKZip.log"));
    CHECK(!Exists("Hdd:\\lote\\MKZip.log"));
    CHECK(!Exists("Hdd:\\lote\\destino\\MKZip.log"));
    CHECK(!Exists("Hdd:\\MKZip.log"));
    {
        std::string log = ReadAll("Hdd:\\OndeEuQuiser\\MeuMKZip\\MKZip.log");
        CHECK(log.find("copiar (lote)") != std::string::npos);
        CHECK(log.find("excluir (lote)") != std::string::npos);
        CHECK(log.find("mover (lote)") != std::string::npos);
        CHECK(log.find("tempo:") != std::string::npos);
        CHECK(log.find("MB/s") != std::string::npos);
    }
    App_Shutdown();
}

// ------------------------------------------------- log na pasta do app
static void TestLogNaPastaDoApp(const std::string& shotDir)
{
    printf("-- log resolvido da pasta do próprio módulo\n");
    // puro: qualquer pasta onde a pessoa colocar o MKZip
    CHECK_STR(Log_PathForModule("Hdd:\\OndeEuQuiser\\MeuMKZip\\default.xex"),
              "Hdd:\\OndeEuQuiser\\MeuMKZip\\MKZip.log");
    CHECK_STR(Log_PathForModule("Usb0:\\Apps\\Outro\\default.xex"),
              "Usb0:\\Apps\\Outro\\MKZip.log");
    CHECK_STR(Log_PathForModule("Game:\\default.xex"), "Game:\\MKZip.log");
    // caminho de dispositivo do kernel (ExLoadedImageName no console)
    CHECK_STR(Log_PathForModule("\\Device\\Harddisk0\\Partition1\\Foo\\default.xex"),
              "Hdd:\\Foo\\MKZip.log");
    CHECK_STR(Log_PathForModule("\\Device\\Mass1\\Foo\\default.xex"),
              "Usb1:\\Foo\\MKZip.log");
    // sem módulo: game: (pasta do título lançado), nunca pasta fixa
    CHECK_STR(Log_PathForModule(""), "Game:\\MKZip.log");
    CHECK_STR(Log_PathForModule("default.xex"), "Game:\\MKZip.log");

    // extrair/testar pelo fluxo real do app também vão para o log
    App_Init();
    Idle(100);
    for (int i = 0; i < 40 && App_Selected() && App_Selected()->name != "amostras"; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    for (int i = 0; i < 40 && App_Selected() && App_Selected()->name != "teste.zip"; ++i)
        Press(BTN_DOWN);
    CHECK(App_Selected() && App_Selected()->name == "teste.zip");
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_TEST; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);
    for (int i = 0; i < 200 && g_app.mode == MODE_PROGRESS; ++i) Idle(50);
    CHECK(g_app.mode == MODE_RESULT && g_app.resultOk);
    Press(BTN_B);
    for (int i = 0; i < 40 && App_Selected() && App_Selected()->name != "teste.zip"; ++i)
        Press(BTN_DOWN);
    Press(BTN_Y);
    for (int i = 0; i < 20 && g_app.ctxItems[g_app.ctxSel].action != CTX_EXTRACT_HERE; ++i)
        Press(BTN_DOWN);
    Press(BTN_A);                       // diálogo Extrair (aqui)
    CHECK(g_app.mode == MODE_DIALOG && g_app.dialog == DLG_EXTRACT);
    Press(BTN_A);                       // confirma: extrai aqui (pasta navegada)
    for (int i = 0; i < 200 && g_app.mode == MODE_PROGRESS; ++i) Idle(50);
    CHECK(g_app.mode == MODE_RESULT && g_app.resultOk);
    Press(BTN_B);
    std::string log = ReadAll(Log_Path());
    CHECK(log.find("testar: teste.zip") != std::string::npos);
    CHECK(log.find("extrair: teste.zip") != std::string::npos);
    // extraiu na pasta navegada, mas o log NÃO nasceu lá
    CHECK(!Exists("Hdd:\\amostras\\MKZip.log"));
    CHECK(!Exists("Hdd:\\MKZip.log"));
    if (!shotDir.empty()) Shot(shotDir, "35-log-pasta-do-app.ppm");
    App_Shutdown();
}


int main(int argc, char** argv)
{
    std::string shotDir = argc > 1 ? argv[1] : "";
    Plat::MountDrives();
    // O "default.xex" simulado mora numa pasta qualquer, de propósito
    // fora de qualquer pasta fixa: o MKZip.log tem que nascer lá.
    MkDirs("Hdd:\\OndeEuQuiser\\MeuMKZip");
    setenv("SE7EN_TEST_MODULE_PATH",
           "Hdd:\\OndeEuQuiser\\MeuMKZip\\default.xex", 1);
    TestMenu();
    TestMedia();
    TestNamesAndPaths();
    TestFont();
    TestListAndExtract();
    TestSplit();
    TestCopyDeleteRename();
    TestAppFlow(shotDir);
    TestText(shotDir);
    TestCelular(shotDir);
    TestSelectionTime(shotDir);
    TestLogNaPastaDoApp(shotDir);
    printf("\n%d verificações, %d falhas\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
