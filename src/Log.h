// Log.h - MKZip.log na pasta onde o próprio MKZip está.
//
// Decisão do Maycon (2026-12-30): sem pasta padrão. O log é gerado
// SÓ na pasta do default.xex em execução, descoberta em tempo de
// execução a partir do caminho do próprio módulo
// (Plat::ModulePath) — não é caminho fixo, não é a pasta navegada
// e não é a raiz do HD (a menos que o app esteja na raiz mesmo).
// Uma linha leve por operação (copiar/mover/excluir/extrair/testar/
// cópia e envio do celular) com resultado, tempo e MB/s; tempo e
// MB/s continuam também na tela. O log automático do runtime xsdk
// (default.log) segue desligado no link: ele poderia cair na raiz
// do HD/USB se a pasta do app não aceitasse escrita, e o único log
// do MKZip é este.
#pragma once
#include "Platform.h"

void        Log_Init();   // resolve a pasta do módulo e abre o log
void        Log_Line(const std::string& line);
void        Log_Operation(const char* tipo, const std::string& nome,
                          int itens, u64 bytes, unsigned duracaoMs,
                          const char* resultado);
std::string Log_Path();   // caminho resolvido do MKZip.log ("" antes do Log_Init)
// Puro/testável: pasta do módulo -> "<pasta>\MKZip.log". Traduz o
// caminho de dispositivo do kernel (\Device\Harddisk0\Partition1\...,
// \Device\Mass0\...) para a unidade do app (Hdd:\..., Usb0:\...).
// Sem caminho de módulo, cai para "Game:\MKZip.log" — game: é a
// pasta de onde o título foi lançado, ou seja, a pasta do próprio
// .xex, nunca uma pasta fixa.
std::string Log_PathForModule(const std::string& modulePath);
