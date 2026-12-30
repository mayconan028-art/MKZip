// Player.h - player MP3 embutido (v3), decodificado com o minimp3
// (third_party/minimp3, CC0). Uma thread própria lê o arquivo, decodifica,
// reamostra para 48 kHz estéreo e alimenta Plat::AudioWrite; a tela só lê os
// campos voláteis e chama pausa/busca/parar.
#pragma once
#include "Platform.h"

struct Mp3Player
{
    // entrada
    std::string path;
    std::string title;           // do ID3v2; vazio = a tela usa o nome do arquivo
    std::string artist;          // do ID3v2; pode ficar vazio

    // estado - escrito pela thread do player, lido pela tela
    volatile bool paused;
    volatile bool finished;      // chegou ao fim do arquivo
    volatile bool failed;        // erro; ver "error"
    volatile int  positionSec;   // posição aproximada, em segundos
    volatile int  durationSec;   // 0 = desconhecida
    volatile int  hz;            // taxa do arquivo (ex.: 44100), 0 até o 1º frame
    volatile int  bitrateKbps;   // do 1º frame válido
    volatile int  channels;      // 1 ou 2
    std::string   error;         // pt-BR, válido quando failed

    // internos
    void*         thread;
    void*         mutex;         // protege seekDelta
    volatile bool stop;
    volatile int  seekDelta;     // busca pendente, em segundos (+/-)

    Mp3Player()
        : paused(false), finished(false), failed(false),
          positionSec(0), durationSec(0), hz(0), bitrateKbps(0), channels(0),
          thread(0), mutex(0), stop(false), seekDelta(0) {}
};

// Começa a tocar (lê o ID3 antes de voltar). Nunca devolve nulo: se algo
// falhar, o player volta com failed=true e a mensagem em error.
Mp3Player* Player_Start(const std::string& path);
void       Player_TogglePause(Mp3Player* p);
// Busca aproximada (ex.: +10 / -10 s). Só registra o pedido; a thread do
// player aplica sem travar a tela. Chamadas seguidas somam.
void       Player_SeekSeconds(Mp3Player* p, int deltaSec);
void       Player_Stop(Mp3Player* p);   // para e espera a thread terminar
void       Player_Free(Mp3Player* p);   // Stop + libera a memória

// Lê título/artista do ID3v2 (TIT2/TPE1; UTF-16 com/sem BOM, UTF-8 e
// Latin-1), convertidos para UTF-8. Devolve false se não houver tag ou
// nenhum dos dois campos.
bool Mp3_ParseId3(const std::string& path, std::string& title, std::string& artist);
