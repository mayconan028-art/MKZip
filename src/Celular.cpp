// Celular.cpp - cliente do protocolo v4 do plugin MKUSB.
// Layout das structs idêntico ao protocolo.h do plugin (conferido:
// item 104, estado 13888, pedido 312 bytes nos dois compiladores).
#include "Celular.h"
#include <string.h>

namespace
{

const u32 kMagic = 0x43555342u;          // "CUSB"
const u32 kVersao = 4u;
const unsigned kItensMax = 128;
const unsigned kNomeMax = 80;
const unsigned kCaminhoMax = 192;

// Mailbox em caminho fixo conhecido dos dois lados — a ÚNICA exceção
// ao "sem pasta padrão" (2026-12-30): o MKUSB é um plugin residente
// carregado pelo DashLaunch/MKLoader e não tem como saber onde a
// pessoa colocou o MKZip; o protocolo v4 atual procura
// estado.bin/pedido.bin exatamente aqui. Isso NÃO obriga o MKZip a
// ficar nesta pasta: o app pode estar em qualquer lugar (o log dele
// nasce junto do default.xex); esta pasta de dados é só a conversa
// com o plugin. Mover a mailbox para a pasta real do app exigiria o
// plugin descobrir esse caminho (protocolo novo nos dois lados) —
// não feito para não quebrar a comunicação com o MKUSB atual.
const char* kDadosDir = "Hdd:\\Apps\\MKZip\\dados";
const char* kEstadoPath = "Hdd:\\Apps\\MKZip\\dados\\estado.bin";
const char* kPedidoPath = "Hdd:\\Apps\\MKZip\\dados\\pedido.bin";

void EnsureDados()
{
    Plat::CreateDir("Hdd:\\Apps");
    Plat::CreateDir("Hdd:\\Apps\\MKZip");
    Plat::CreateDir(kDadosDir);
}

// Limpeza da pasta antiga: apaga só os arquivos conhecidos de
// mailbox/log e a pasta somente se ficar vazia. Se houver arquivo
// do usuário (ex.: copia\\ com jogos), preserva tudo.
void CleanupOldMailbox()
{
    static const char* known[] = {
        "Hdd:\\CelularUSB\\log.txt",
        "Hdd:\\CelularUSB\\MKZip.log",
        "Hdd:\\CelularUSB\\estado.bin",
        "Hdd:\\CelularUSB\\pedido.bin",
        "Hdd:\\CelularUSB\\automatico.txt",
    };
    for (unsigned i = 0; i < sizeof(known) / sizeof(known[0]); ++i)
        Plat::DeleteFile(known[i]);
    Plat::DeleteDir("Hdd:\\CelularUSB");   // kernel recusa se não vazia
}

struct WireItem
{
    u32 handle;
    u64 tamanho;
    u16 formato;                          // 0x3001 = pasta
    u16 reservado;
    char nome[kNomeMax];
};

struct WireEstado
{
    u32 magic, versao, sequencia, pedidoConfirmado;
    u32 fase, geracao, tentativa, lento;
    char fabricante[32];
    char modelo[64];
    u32 capacidadeMb, livreMb;
    u32 pastaHandle;
    char caminho[kCaminhoMax];
    u32 totalItens, nItens;
    WireItem itens[kItensMax];
    char copiaNome[kNomeMax];
    u64 copiaFeito, copiaTotal;
    u32 copiaKbps;
    char mensagem[128];
    u32 soma;
};

struct WirePedido
{
    u32 magic, versao, sequencia, comando, handle;
    u64 tamanho;
    char nome[kNomeMax];
    char caminho[kCaminhoMax];
    u32 soma;
};

u32 Soma(const void* dados, unsigned bytes)
{
    const u32* palavras = (const u32*)dados;
    u32 soma = 0x9E3779B9u;
    for (unsigned i = 0; i < bytes / 4u; ++i)
        soma = soma * 31u + palavras[i];
    return soma;
}

std::string Texto(const char* s, unsigned max)
{
    unsigned n = 0;
    while (n < max && s[n]) ++n;
    return std::string(s, n);
}

void CopiaTexto(char* dst, unsigned max, const std::string& s)
{
    unsigned n = (unsigned)s.size();
    if (n >= max) n = max - 1;
    memcpy(dst, s.data(), n);
    dst[n] = 0;
}

CelState s_state;
u32 s_nextSeq = 1;
u32 s_seenSeq = 0;
bool s_seenValid = false;

bool ReadWire(const char* path, void* dst, unsigned bytes)
{
    void* h = Plat::FileOpenRead(path);
    if (!h) return false;
    unsigned got = 0;
    while (got < bytes)
    {
        int r = Plat::FileRead(h, (char*)dst + got, bytes - got);
        if (r <= 0) break;
        got += (unsigned)r;
    }
    Plat::FileClose(h);
    return got == bytes;
}

bool WriteWire(const char* path, const void* src, unsigned bytes)
{
    void* h = Plat::FileCreate(path);
    if (!h) return false;
    bool ok = Plat::FileWrite(h, src, bytes);
    Plat::FileClose(h);
    return ok;
}

u32 SendPedido(u32 comando, u32 handle, u64 tamanho,
               const std::string& nome, const std::string& caminho)
{
    WirePedido p;
    memset(&p, 0, sizeof(p));
    p.magic = kMagic;
    p.versao = kVersao;
    p.sequencia = s_nextSeq;
    p.comando = comando;
    p.handle = handle;
    p.tamanho = tamanho;
    CopiaTexto(p.nome, kNomeMax, nome);
    CopiaTexto(p.caminho, kCaminhoMax, caminho);
    p.soma = Soma(&p, (unsigned)((const char*)&p.soma - (const char*)&p));
    EnsureDados();
    if (!WriteWire(kPedidoPath, &p, sizeof(p))) return 0;
    return s_nextSeq++;
}

} // namespace

void Celular_Init(unsigned seqBase)
{
    EnsureDados();
    CleanupOldMailbox();
    s_state = CelState();
    s_seenValid = false;
    s_seenSeq = 0;
    s_nextSeq = (seqBase & 0x3FFFFFFFu) * 4u + 1u;
    if (s_nextSeq == 0) s_nextSeq = 1;
}

bool Celular_Poll()
{
    WireEstado w;
    if (!ReadWire(kEstadoPath, &w, sizeof(w)) ||
        w.magic != kMagic || w.versao != kVersao ||
        w.soma != Soma(&w, (unsigned)((const char*)&w.soma - (const char*)&w)))
    {
        if (s_seenValid)
        {
            // estado sumiu/rasgou: mantém o último válido por um ciclo;
            // se o plugin morreu, a tela mostra a última notícia e o
            // usuário pode atualizar. Só marca inválido se nunca leu.
            return false;
        }
        return false;
    }
    if (s_seenValid && w.sequencia == s_seenSeq) return false;
    s_seenValid = true;
    s_seenSeq = w.sequencia;

    CelState s;
    s.valid = true;
    s.fase = (int)w.fase;
    s.lento = w.lento != 0;
    s.fabricante = Texto(w.fabricante, sizeof(w.fabricante));
    s.modelo = Texto(w.modelo, sizeof(w.modelo));
    s.capacidadeBytes = (u64)w.capacidadeMb * 1024u * 1024u;
    s.livreBytes = (u64)w.livreMb * 1024u * 1024u;
    s.pastaHandle = w.pastaHandle;
    s.caminho = Texto(w.caminho, sizeof(w.caminho));
    s.totalItens = w.totalItens;
    unsigned n = w.nItens;
    if (n > kItensMax) n = kItensMax;
    for (unsigned i = 0; i < n; ++i)
    {
        CelItem it;
        it.handle = w.itens[i].handle;
        it.size = w.itens[i].tamanho;
        it.isDir = w.itens[i].formato == 0x3001u;
        it.name = Texto(w.itens[i].nome, kNomeMax);
        s.itens.push_back(it);
    }
    s.copiaNome = Texto(w.copiaNome, kNomeMax);
    s.copiaFeito = w.copiaFeito;
    s.copiaTotal = w.copiaTotal;
    s.copiaKbps = w.copiaKbps;
    s.mensagem = Texto(w.mensagem, sizeof(w.mensagem));
    s.sequencia = w.sequencia;
    s.pedidoConfirmado = w.pedidoConfirmado;
    s_state = s;
    return true;
}

const CelState& Celular_State() { return s_state; }
bool Celular_Ready() { return s_state.valid && s_state.fase == CEL_PRONTO; }

u32 Celular_Listar(u32 pastaHandle, const std::string& caminho)
{
    return SendPedido(2, pastaHandle, 0, "", caminho);
}

u32 Celular_Copiar(u32 handle, u64 tamanho, const std::string& nome,
                   const std::string& destinoAbsoluto)
{
    return SendPedido(3, handle, tamanho, nome, destinoAbsoluto);
}

u32 Celular_Enviar(u32 pastaHandle, const std::string& nome, u64 tamanho,
                   const std::string& origemAbsoluta)
{
    return SendPedido(5, pastaHandle, tamanho, nome, origemAbsoluta);
}

u32 Celular_Cancelar() { return SendPedido(4, 0, 0, "", ""); }

// ---- simulação para os testes ----

bool Celular_SimulateState(const CelState& estado)
{
    WireEstado w;
    memset(&w, 0, sizeof(w));
    w.magic = kMagic;
    w.versao = kVersao;
    w.sequencia = estado.sequencia;
    w.pedidoConfirmado = estado.pedidoConfirmado;
    w.fase = (u32)estado.fase;
    w.lento = estado.lento ? 1 : 0;
    CopiaTexto(w.fabricante, sizeof(w.fabricante), estado.fabricante);
    CopiaTexto(w.modelo, sizeof(w.modelo), estado.modelo);
    w.capacidadeMb = (u32)(estado.capacidadeBytes / (1024u * 1024u));
    w.livreMb = (u32)(estado.livreBytes / (1024u * 1024u));
    w.pastaHandle = estado.pastaHandle;
    CopiaTexto(w.caminho, sizeof(w.caminho), estado.caminho);
    w.totalItens = estado.totalItens;
    unsigned n = (unsigned)estado.itens.size();
    if (n > kItensMax) n = kItensMax;
    w.nItens = n;
    for (unsigned i = 0; i < n; ++i)
    {
        w.itens[i].handle = estado.itens[i].handle;
        w.itens[i].tamanho = estado.itens[i].size;
        w.itens[i].formato = estado.itens[i].isDir ? 0x3001u : 0x3000u;
        CopiaTexto(w.itens[i].nome, kNomeMax, estado.itens[i].name);
    }
    CopiaTexto(w.copiaNome, kNomeMax, estado.copiaNome);
    w.copiaFeito = estado.copiaFeito;
    w.copiaTotal = estado.copiaTotal;
    w.copiaKbps = estado.copiaKbps;
    CopiaTexto(w.mensagem, sizeof(w.mensagem), estado.mensagem);
    w.soma = Soma(&w, (unsigned)((const char*)&w.soma - (const char*)&w));
    EnsureDados();
    return WriteWire(kEstadoPath, &w, sizeof(w));
}

bool Celular_ReadPedido(CelPedidoLido& out)
{
    WirePedido p;
    if (!ReadWire(kPedidoPath, &p, sizeof(p)) ||
        p.magic != kMagic || p.versao != kVersao ||
        p.soma != Soma(&p, (unsigned)((const char*)&p.soma - (const char*)&p)))
        return false;
    out.comando = p.comando;
    out.handle = p.handle;
    out.tamanho = p.tamanho;
    out.nome = Texto(p.nome, kNomeMax);
    out.caminho = Texto(p.caminho, sizeof(p.caminho));
    out.sequencia = p.sequencia;
    return true;
}
