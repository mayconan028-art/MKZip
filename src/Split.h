// Split.h - arquivo dividido bruto (v4): "jogo.zip.001", ".002", ".003"...
//
// É o formato que o Celular USB gera ao copiar um arquivo maior que o limite
// de 4 GB do FATX: o arquivo original é cortado em pedaços crus de 3,5 GiB,
// sem cabeçalho nenhum. Juntando as partes na ordem, volta o arquivo
// original byte a byte. Este módulo lê as partes como um arquivo lógico só,
// com seek global (o diretório central do ZIP fica no fim da última parte e
// os offsets dele são globais), sem precisar juntar nada no disco - o que
// nem caberia: o arquivo junto passaria do limite do FATX.
//
// Quem usa:
// - Extract.cpp: o InFile abre dividido de forma transparente, então ZIP,
//   TAR, TGZ e GZ listam/extraem sem saber das partes; o 7z idem, pelo
//   stream com seek (Fmt_7z.cpp).
// - Fmt_Rar.cpp: o UnRAR abre o arquivo pelo nome, então a primeira parte é
//   registrada como "arquivo virtual" (Split_RegisterVirtual) e a camada
//   POSIX dele - o shim do Xbox (xbox_posix.cpp) ou, nos testes do PC, o
//   tests/unrar_wrap_linux.cpp - serve as leituras concatenadas.
#pragma once
#include "Platform.h"

// O nome termina em ".001", ".002"... (3 ou mais dígitos, valor >= 1)?
// Devolve o número da parte em *partOut (se não for nulo) e a largura do
// número em *widthOut. Não confere a extensão do compactado: quem chama
// decide se "nome.<ext>.001" é um compactado dividido (DetectArchiveType).
bool SplitPartSuffix(const std::string& fileName, int* partOut = 0, int* widthOut = 0);

// "Hdd:\pasta\jogo.zip.003" -> "Hdd:\pasta\jogo.zip.001" (mesma largura).
// Se não for parte de dividido, devolve o caminho como veio.
std::string SplitFirstPartPath(const std::string& path);

// Troca o número da parte: ("...jogo.zip.001", 12) -> "...jogo.zip.012".
std::string SplitPartPath(const std::string& anyPartPath, int part);

// ---- leitura concatenada ----
struct SplitSource;   // opaco; definido em Split.cpp

// Abre o conjunto a partir de qualquer parte (redireciona para a .001).
// Enumera .001, .002, ... enquanto existirem. Falha (0) com *error em pt-BR
// nomeando a parte quando a .001 não existe ou quando falta uma parte do
// meio (a seguinte existe, então não é só o fim do conjunto).
SplitSource* Split_Open(const std::string& anyPartPath, std::string* error);
s64  Split_Size(SplitSource* s);                       // soma das partes
int  Split_PartCount(SplitSource* s);
int  Split_Read(SplitSource* s, void* buf, unsigned n);  // bytes lidos, -1 em erro
bool Split_Seek(SplitSource* s, s64 pos, int origin);    // 0=set, 1=cur, 2=end
s64  Split_Tell(SplitSource* s);
void Split_Close(SplitSource* s);
// Erro de leitura (parte que sumiu no meio, unidade removida), pt-BR.
std::string Split_Error(SplitSource* s);

// ---- arquivo virtual para bibliotecas que abrem pelo nome (UnRAR) ----
// Registra libName (o caminho como a biblioteca o recebe, ex. via
// Plat::LibPath) como o conjunto dividido de anyPartPath (caminho do app,
// com '\'). A camada POSIX consulta o registro ao abrir/statar libName e
// serve as partes concatenadas. Um registro por vez basta (os trabalhos
// rodam um de cada vez), mas vários nomes podem coexistir.
bool Split_RegisterVirtual(const std::string& libName, const std::string& anyPartPath,
                           std::string* error);
void Split_UnregisterVirtual(const std::string& libName);
// Tamanho total se libName está registrado; -1 se não está.
s64  Split_VirtualSize(const std::string& libName);
// Nova fonte de leitura para libName (cada abertura tem a sua posição);
// 0 se libName não está registrado.
SplitSource* Split_OpenVirtual(const std::string& libName);
