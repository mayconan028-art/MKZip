// Files.h - copiar/colar, recortar/colar (mover) e excluir (menu Y), no
// mesmo padrão do ExtractJob: thread trabalhadora, progresso, cancelar
// com B, erros em pt-BR.
//
// Decisões de segurança:
// - Colar NUNCA sobrescreve: se já existir algo com o mesmo nome na pasta de
//   destino, a cópia entra como "nome (2)", "nome (3)"... (igual à pasta de
//   extração) e a tela de resultado avisa. Nada é apagado em silêncio.
// - Não dá para colar uma pasta dentro dela mesma, nem excluir a raiz de
//   uma unidade.
// - Mover na mesma unidade renomeia o caminho (instantâneo, sem copiar
//   bytes). Entre unidades, copia, confere os tamanhos e só então apaga
//   a origem; cancelar durante a cópia mantém a origem intacta.
// - Cancelar a cópia apaga só o arquivo parcial; o que já copiou fica.
// - Nomes são ajustados às regras FATX (42 caracteres) ao copiar de
//   unidades que aceitam nomes maiores (USB/DVD).
#pragma once
#include "Platform.h"
#include "Extract.h"   // FormatBytes, PathJoin, FatxSafeName, StrFormat...

enum FileOp { FILEOP_COPY, FILEOP_DELETE, FILEOP_MOVE };

struct FileJob
{
    FileOp      op;
    std::string srcPath;     // copiar: origem; excluir: o que apagar
    std::string dstDir;      // copiar: pasta de destino
    std::string dstPath;     // copiar: destino final (com " (2)" se precisou)
    bool        srcIsDir;

    volatile u64  bytesDone, bytesTotal;
    volatile int  filesDone, filesTotal;
    volatile bool cancel;
    volatile bool finished;
    unsigned      startMs, endMs;

    bool        success;
    bool        renamed;     // destino ganhou " (2)" ou nome ajustado ao FATX
    bool        moveCopied;  // mover: destino pronto/conferido (origem pode ter ficado)
    int         failed;      // itens que não deram certo (excluir continua)

    void*       mutex;
    void*       thread;
    std::string current;     // protegido pelo mutex
    std::string error;       // protegido pelo mutex
};

FileJob* FileJob_StartCopy(const std::string& src, bool srcIsDir, const std::string& dstDir);
FileJob* FileJob_StartMove(const std::string& src, bool srcIsDir, const std::string& dstDir);
FileJob* FileJob_StartDelete(const std::string& path, bool isDir);
void     FileJob_Free(FileJob* job);         // espera a thread terminar
std::string FileJob_Current(FileJob* job);
std::string FileJob_Error(FileJob* job);

// ---- regras puras (testáveis sem console) ----

// "Hdd:\" ou "Usb0:\" — nunca excluir/renomear isso.
bool IsDriveRoot(const std::string& path);
// child está dentro de parent (ou é o próprio parent)? Sem diferenciar caixa.
bool PathIsInside(const std::string& child, const std::string& parent);
// Os dois caminhos estão na mesma unidade ("Hdd:" == "hdd:")? Mover dentro
// dela renomeia; entre unidades copia e depois apaga a origem.
bool SameDrivePath(const std::string& a, const std::string& b);
// Nome válido no FATX: 1..42 caracteres, só letras/números e !#$%&'()-.@[]^_`{}~
// e espaço (sem espaço/ponto no fim, sem "." nem ".."). why recebe o motivo.
bool FatxNameIsValid(const std::string& name, std::string* why);
// dir\name, ou dir\name (2), (3)... se já existir. renamed avisa se mudou.
std::string UniqueDestPath(const std::string& dir, const std::string& name, bool* renamed);
