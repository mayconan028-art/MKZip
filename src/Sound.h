// Sound.h - sons curtos de interface, sintetizados (sem material de
// terceiros): navegar, confirmar, voltar, erro e conclusão. Thread
// própria com fila de 1 som (o mais novo substitui o pendente), para
// nunca travar a navegação. Com o player MP3 tocando, os sons de
// interface ficam mudos para não brigar pela saída de áudio.
#pragma once

enum UiSound
{
    SND_NAV = 0,    // cima/baixo, LB/RB
    SND_CONFIRM,    // A
    SND_BACK,       // B
    SND_ERROR,      // falha
    SND_DONE        // cópia/extração concluída
};

void Sound_Init();                    // lê a preferência salva (ligado por padrão)
void Sound_Shutdown();
void Sound_Play(UiSound s);
bool Sound_Enabled();
void Sound_SetEnabled(bool on);       // salva a preferência
void Sound_SetPlayerActive(bool on);  // MP3 tocando: interface muda
int  Sound_PlayedCount();             // testes: sons efetivamente tocados
