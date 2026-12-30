// Celular.h - aba "Celular" (v7): cliente do plugin residente MKUSB.
//
// Quem conversa com o celular pelo cabo é o plugin (DashLaunch); o
// MKZip só manda pedidos e lê o estado pela caixa de correio em
// Hdd:\Apps\MKZip\dados\ (estado.bin / pedido.bin), protocolo v4.
// Esse caminho fixo é só da conversa com o plugin residente (que não
// sabe onde o MKZip foi colocado); o MKZip em si pode ficar em
// qualquer pasta. O mesmo
// desenho do Teste 10 do plugin. Structs de tamanho fixo com magic,
// versão e soma; leitura rasgada é descartada e tentada de novo.
#pragma once
#include "Platform.h"

enum CelFase
{
    CEL_SEM_CELULAR = 0,   // plugue o celular (ou plugin acordando)
    CEL_CONECTANDO  = 1,   // reconhecido, abrindo a conversa
    CEL_PRONTO      = 2,   // lista válida
    CEL_COPIANDO    = 3,   // cópia/envio em andamento
    CEL_ERRO        = 4    // mensagem explica
};

struct CelItem
{
    u32         handle;
    u64         size;      // bytes reais (64 bits); 0 = desconhecido
    bool        isDir;
    std::string name;      // UTF-8, pode vir cortado em 80
};

struct CelState
{
    bool        valid;          // estado.bin lido e conferido
    int         fase;           // CelFase
    bool        lento;          // conexão lenta (pacote de 64)
    std::string fabricante, modelo;
    u64         capacidadeBytes, livreBytes;
    u32         pastaHandle;    // pasta cuja lista está abaixo
    std::string caminho;        // ex.: "Download/Xbox 360" ("" = raiz)
    u32         totalItens;     // itens que a pasta tem de verdade
    std::vector<CelItem> itens;
    std::string copiaNome;
    u64         copiaFeito, copiaTotal;
    u32         copiaKbps;
    std::string mensagem;       // última notícia, em português
    u32         sequencia;
    u32         pedidoConfirmado;
    CelState() : valid(false), fase(CEL_SEM_CELULAR), lento(false),
                 capacidadeBytes(0), livreBytes(0), pastaHandle(0xFFFFFFFFu),
                 totalItens(0), copiaFeito(0), copiaTotal(0), copiaKbps(0),
                 sequencia(0), pedidoConfirmado(0) {}
};

void            Celular_Init(unsigned seqBase);
// Lê estado.bin; devolve true se algo mudou desde a última leitura.
bool            Celular_Poll();
const CelState& Celular_State();
bool            Celular_Ready();          // válido e fase PRONTO

// Pedidos (devolvem a sequência do pedido, 0 se não deu para gravar).
u32 Celular_Listar(u32 pastaHandle, const std::string& caminho);
// destinoAbsoluto: pasta no Xbox ("Hdd:\Jogos"); o plugin confere a
// lista branca e grava "nome (2)" se já existir, sem apagar nada.
u32 Celular_Copiar(u32 handle, u64 tamanho, const std::string& nome,
                   const std::string& destinoAbsoluto);
// Xbox -> celular: pastaHandle 0xFFFFFFFF = raiz do celular.
u32 Celular_Enviar(u32 pastaHandle, const std::string& nome, u64 tamanho,
                   const std::string& origemAbsoluta);
u32 Celular_Cancelar();

// ---- só para os testes no PC: simula o plugin do outro lado ----
bool Celular_SimulateState(const CelState& estado);
struct CelPedidoLido
{
    u32 comando, handle;
    u64 tamanho;
    std::string nome, caminho;
    u32 sequencia;
};
bool Celular_ReadPedido(CelPedidoLido& out);
