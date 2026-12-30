// Extract.h - trabalhos de extração em segundo plano, compartilhados por
// todos os formatos, e a listagem de conteúdo (ver o que há no compactado).
#pragma once
#include "Platform.h"
#include "Split.h"
#include <set>

enum ArcType { ARC_NONE = 0, ARC_ZIP, ARC_7Z, ARC_RAR, ARC_TAR, ARC_TGZ, ARC_GZ };

// Reconhece também arquivo dividido bruto (v4): "jogo.zip.001" é ZIP,
// "jogo.tar.gz.002" é TGZ etc. (ver Split.h).
ArcType     DetectArchiveType(const std::string& fileName);
// Número da parte se for dividido ("jogo.zip.002" -> 2), senão 0.
int         SplitPartNumber(const std::string& fileName);
const char* ArcTypeLabel(ArcType t);         // "ZIP", "7Z", ...
const char* ArcTypeDescription(ArcType t);   // "Arquivo ZIP", ...
// "Arquivo ZIP" ou, dividido, "Arquivo ZIP dividido (parte 2)"
std::string ArcTypeDescriptionFor(ArcType t, int splitPart);
u32         ArcTypeColor(ArcType t);
std::string RarFirstVolume(const std::string& path);   // ".part3.rar" -> ".part1.rar"

struct ExtractJob
{
    // entrada (definir antes de começar)
    std::string archivePath;
    std::string outDir;          // sem '\' no fim
    ArcType     type;
    bool        testOnly;        // v6: só verificar integridade, sem extrair
    std::string onlyEntry;       // vazio = tudo; senão só este item (e, se for
                                 // pasta, tudo dentro dela) - nome como está
                                 // gravado no compactado, ex. "pasta/jogo.xex"

    // progresso - escrito pelo trabalhador, lido pela tela
    volatile u64  bytesDone, bytesTotal;
    volatile int  filesDone, filesTotal;
    volatile bool cancel;
    volatile bool finished;
    volatile bool waitingForInput;
    bool          progressFromInput;  // o back-end atualiza bytesDone sozinho
    unsigned      startMs, endMs;

    // resultado
    bool        success;
    int         skipped;          // itens inseguros/sem suporte pulados
    int         damaged;          // v6: itens danificados no teste (ZIP)
    std::string damagedInfo;      // v6: erro do primeiro item danificado
    int         renamed;          // nomes ajustados às regras FATX
    std::string password;         // reaproveitada entre itens/volumes

    // internos
    void*       mutex;
    void*       thread;
    std::string current;          // protegido pelo mutex
    std::string error;            // protegido pelo mutex
    std::set<std::string> madeDirs;
};

// onlyEntry vazio extrai o compactado inteiro (comportamento da v1).
ExtractJob* Job_Start(const std::string& archive, const std::string& outDir, ArcType type,
                      const std::string& onlyEntry = std::string());
// v6: "Testar arquivo" — lê o compactado inteiro conferindo CRC de cada
// item, sem gravar nada. Hoje só ZIP (inclui dividido .zip.001).
ExtractJob* Job_StartTest(const std::string& archive, ArcType type);
void        Job_Free(ExtractJob* job);           // espera a thread terminar
std::string Job_Current(ExtractJob* job);
std::string Job_Error(ExtractJob* job);

// ---- listagem de conteúdo (tela "Ver conteúdo") ----

struct ArcEntry
{
    std::string name;            // caminho como gravado, ex. "pasta/jogo.xex"
    bool        isDir;
    u64         size;            // tamanho descompactado (0 em pasta)
    bool        encrypted;       // protegido por senha (quando dá para saber)
};

struct ListJob
{
    std::string archivePath;
    ArcType     type;
    std::vector<ArcEntry> entries;   // válido depois de finished
    std::string error;               // pt-BR, válido depois de finished
    std::string password;            // RAR com cabeçalho protegido
    volatile bool cancel;
    volatile bool finished;
    volatile bool waitingForInput;
    bool        success;
    void*       thread;
};

ListJob* List_Start(const std::string& archive, ArcType type);
void     List_Free(ListJob* job);            // espera a thread terminar

// ---- ajudantes dos back-ends de formato (thread trabalhadora) ----
inline bool Job_Cancelled(ExtractJob* j) { return j->cancel; }
void Job_SetTotals(ExtractJob* j, u64 bytes, int files);
void Job_SetCurrent(ExtractJob* j, const std::string& name);
void Job_Fail(ExtractJob* j, const char* fmt, ...);   // o primeiro erro fica
bool Job_CheckSpace(ExtractJob* j, u64 needed);
bool Job_AskPassword(ExtractJob* j, const char* archiveName);
// Senha para a listagem (RAR com cabeçalho protegido). Texto do teclado sem
// acentos de propósito: o Plat::PromptText do Xbox converte byte a byte.
bool List_AskPassword(ListJob* j, const char* archiveName);

// Este item entra na extração? (onlyEntry vazio = todos; pasta = a subárvore)
bool Job_EntryWanted(ExtractJob* j, const std::string& entryName);

// Transforma um caminho gravado no compactado ("a/b/c.txt", UTF-8) num caminho
// de saída seguro dentro de outDir. Recusa caminhos absolutos e "..".
// Cria as pastas pai.
bool Job_OutputPath(ExtractJob* j, const std::string& entryName, bool isDir, std::string& outPath);

// Arquivo de saída com buffer, que reporta progresso e confere o cancelar
struct OutFile
{
    void*    h;
    u8*      buf;
    unsigned used;
    bool     ok;
    OutFile() : h(0), buf(0), used(0), ok(false) {}
};
bool Out_Open(ExtractJob* j, OutFile& o, const std::string& path);
bool Out_Write(ExtractJob* j, OutFile& o, const void* data, unsigned n);
bool Out_Close(ExtractJob* j, OutFile& o, bool keep);   // keep=false apaga o parcial

// Entrada com buffer. Abre arquivo único ou dividido bruto (.001/.002...)
// de forma transparente: fileSize e os seeks são globais, como se as partes
// fossem um arquivo só. Se a abertura falhar por parte faltando, error traz
// a mensagem em pt-BR nomeando a parte (senão fica vazio).
struct InFile
{
    void* h;                 // arquivo único (0 quando dividido)
    SplitSource* split;      // conjunto dividido (0 quando arquivo único)
    u8*   buf;
    unsigned pos, len;
    s64   bufStart;          // offset global de buf[0]
    s64   rawPos;            // offset global do próximo byte a ler da fonte
    s64   fileSize;          // tamanho lógico (soma das partes, se dividido)
    unsigned rawChunk;       // teto de cada leitura crua (0 = buffer inteiro);
                             // a v5 usa 16 KiB na segunda tentativa de um item
    std::string error;       // pt-BR; válido quando InFile_Open falha
    InFile() : h(0), split(0), buf(0), pos(0), len(0), bufStart(0), rawPos(0),
               fileSize(0), rawChunk(0) {}
};
bool InFile_Open(InFile& f, const std::string& path);
int  InFile_Read(InFile& f, void* dst, unsigned n);     // bytes lidos
bool InFile_Seek(InFile& f, s64 pos);
void InFile_SetRawChunk(InFile& f, unsigned n);   // 0 volta ao padrão
s64  InFile_Tell(InFile& f);
void InFile_Close(InFile& f);

// Back-ends de formato (Fmt_*.cpp)
bool Extract_Zip(ExtractJob* j);
bool Extract_Tar(ExtractJob* j, bool gzip);
bool Extract_Gz(ExtractJob* j);
bool Extract_7z(ExtractJob* j);
bool Extract_Rar(ExtractJob* j);
bool List_Zip(ListJob* j);
bool List_Tar(ListJob* j, bool gzip);
bool List_Gz(ListJob* j);
bool List_7z(ListJob* j);
bool List_Rar(ListJob* j);

// Utilidades
std::string FatxSafeName(const std::string& name, bool* changed);
std::string FormatBytes(u64 n);              // "1,5 MB" (vírgula decimal)
int         StrFormat(char* buf, int size, const char* fmt, ...);
std::string PathJoin(const std::string& dir, const std::string& name);
std::string PathParent(const std::string& path);   // "Hdd:\a\b" -> "Hdd:\a"
std::string PathName(const std::string& path);     // "Hdd:\a\b.zip" -> "b.zip"
std::string StripArchiveExt(const std::string& name);
bool        EndsWithNoCase(const std::string& s, const char* suffix);
bool        EqualsNoCase(const std::string& a, const std::string& b);
