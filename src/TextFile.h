// TextFile.h - abrir e editar arquivos de texto (.txt/.log/.ini/.cfg)
// dentro do MKZip (pedido do Maycon, 2026-12-24 22:12).
//
// Decisões:
// - Leitura em pedaços de 64 KiB, até TEXT_MAX_BYTES (8 MiB). Arquivo
//   maior abre truncado (só leitura, com aviso na tela): editar um
//   arquivo cortado apagaria o resto ao salvar, então não edita.
// - Codificação preservada ao salvar: UTF-8 (com ou sem BOM), Latin-1
//   (byte solto >= 0x80 que não forma UTF-8 válido) e UTF-16 LE/BE com
//   BOM. Acentos não são corrompidos. A quebra de linha original
//   (CRLF ou LF) também é mantida.
// - Salvar nunca apaga o original sem rede: grava num temporário na
//   mesma pasta, renomeia o original para "<nome>.bak" (ou " (2).bak"
//   se já houver backup) e só então põe o novo no lugar. Se qualquer
//   passo falhar, tenta desfazer e o original fica intacto.
// - A edição é por linha: o teclado na tela do Xbox (XamShowKeyboardUI)
//   aceita no máximo ~256 caracteres, então linha maior que
//   TEXT_MAX_LINE_CHARS não é editável aqui (a tela avisa).
#pragma once
#include "Platform.h"

enum TextEncoding
{
    TEXT_UTF8 = 0,
    TEXT_UTF8_BOM,
    TEXT_LATIN1,
    TEXT_UTF16LE,
    TEXT_UTF16BE
};

enum
{
    TEXT_MAX_BYTES = 8 * 1024 * 1024,   // acima disso: só leitura
    TEXT_MAX_LINE_CHARS = 240           // limite prático do teclado
};

struct TextDoc
{
    std::string path;
    std::string name;
    std::vector<std::string> lines;     // linhas lógicas, em UTF-8, sem \r\n
    TextEncoding encoding;
    std::string newline;                // "\r\n" ou "\n" (o do arquivo)
    bool        trailingNewline;        // arquivo terminava com quebra?
    bool        truncated;              // maior que TEXT_MAX_BYTES
    u64         fileSize;
    TextDoc() : encoding(TEXT_UTF8), newline("\n"), trailingNewline(false),
                truncated(false), fileSize(0) {}
};

// .txt, .log, .ini, .cfg (sem diferenciar caixa)
bool IsTextFileName(const std::string& name);

// Lê o arquivo (em pedaços) e quebra em linhas. error em pt-BR.
bool Text_Load(const std::string& path, TextDoc& doc, std::string& error);

// Bytes do documento na codificação/quebra originais.
std::string Text_Serialize(const TextDoc& doc);

// Salva com temporário + backup .bak (ver cabeçalho). backupPath, se
// dado, recebe o caminho do backup criado. error em pt-BR.
bool Text_Save(const TextDoc& doc, std::string& error,
               std::string* backupPath = 0);

// Quantos caracteres (codepoints UTF-8) a linha tem.
int Text_LineChars(const std::string& line);

// Linha de exibição: uma linha lógica pode virar várias ao quebrar
// para caber na largura da tela.
struct TextDisplayLine
{
    int         logical;    // índice da linha lógica
    bool        first;      // primeira parte da linha lógica
    std::string text;       // trecho em UTF-8 (tabs viram espaços)
};

// Quebra as linhas para caber em maxWidthPx na fonte do corpo.
std::vector<TextDisplayLine> Text_Wrap(const TextDoc& doc, int maxWidthPx);
