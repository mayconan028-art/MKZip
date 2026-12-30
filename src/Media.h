// Media.h - detecção de itens executáveis/tocáveis na listagem (v3):
// .xex (executável do Xbox 360), .mp3 e jogos GOD (Games on Demand).
//
// Um jogo GOD é um container SVOD: um arquivo de cabeçalho (sem extensão,
// no formato de pacote do Xbox: mágica "CON ", "LIVE" ou "PIRS") ao lado de
// uma pasta "<cabeçalho>.data" com os blocos do jogo (Data0000, Data0001...).
// No HD do console ele mora em:
//   Content\0000000000000000\<TitleID em 8 hexadecimais>\00007000\<cabeçalho>
//   Content\0000000000000000\<TitleID em 8 hexadecimais>\00007000\<cabeçalho>.data\Data0000
// (00005000 no lugar de 00007000 para jogos do Xbox original.) Fora dessa
// árvore, o par cabeçalho + pasta ".data" também identifica o GOD.
//
// A detecção é conservadora para não travar a listagem: pasta comum nunca é
// varrida; só pasta com nome de TitleID (8 hexadecimais), 00007000, 00005000
// ou terminada em ".data" procura container dentro dela.
#pragma once
#include "Platform.h"

enum ItemKind { KIND_OTHER = 0, KIND_XEX, KIND_GOD, KIND_MP3, KIND_TEXT };

// Dados do cabeçalho de um container GOD. valid=false quando o arquivo não
// é um cabeçalho GOD reconhecido (os demais campos ficam zerados/vazios,
// só headerPath aponta para o arquivo examinado).
struct GodInfo
{
    bool        valid;
    u32         titleId;      // ex.: 0x4D530910
    u32         mediaId;
    u32         contentType;  // 0x7000 = GOD, 0x5000 = Xbox original
    int         disc;         // disco deste container (0 se não informado)
    int         discs;        // total de discos (0 se não informado)
    std::string title;        // nome do jogo, em UTF-8 ("" se não houver)
    std::string headerPath;   // caminho do arquivo de cabeçalho do container

    GodInfo();
};

// Classifica um item da listagem. name é o nome exibido e fullPath o
// caminho completo (separadores '\'). Se godOut != 0, ele é sempre
// reiniciado e, quando o item é GOD (ou candidato a GOD examinado),
// preenchido com o resultado da leitura do cabeçalho.
ItemKind DetectItemKind(const std::string& name, const std::string& fullPath,
                        bool isDir, GodInfo* godOut);

// Lê e valida o cabeçalho de um container GOD (até 0x1000 bytes).
// Devolve true e preenche out somente com mágica conhecida, contentType
// 0x7000/0x5000 e titleId != 0.
bool ParseGodHeader(const std::string& path, GodInfo& out);

// Procura o container GOD de uma pasta, nesta ordem: arquivos da própria
// pasta com irmão ".data\Data0000", depois dentro das subpastas 00007000 e
// 00005000, e por fim, se a pasta terminar em ".data", o arquivo irmão sem
// o ".data". Não recursa além disso e examina no máximo 256 entradas.
bool FindGodLaunch(const std::string& folder, GodInfo& out);

const char* ItemKindLabel(ItemKind k);        // "XEX", "GOD", "MP3", ""
const char* ItemKindDescription(ItemKind k);  // descrição curta em pt-BR
u32         ItemKindColor(ItemKind k);        // cor 0xAARRGGBB do selo
std::string TitleIdText(u32 titleId);         // "4D530910"
