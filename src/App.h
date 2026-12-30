// App.h - estado do aplicativo, compartilhado pela lógica (App.cpp) e
// pelas telas (Ui.cpp). Interface em pt-BR.
#pragma once
#include "Platform.h"
#include "Gfx.h"
#include "Extract.h"
#include "Files.h"
#include "Media.h"
#include "Player.h"
#include "Celular.h"
#include "TextFile.h"
#include "Log.h"

#define APP_NAME    "MKZip"
#define APP_VERSION "7.0"
#define APP_AUTHOR  "Maycon Antonio"
#define APP_INSTAGRAM "@mayc028"

enum { SCREEN_W = 1280, SCREEN_H = 720 };

// Tema (painéis escuros estilo Aurora)
static const u32 COL_BG         = 0xFF0D1015;
static const u32 COL_BG2        = 0xFF12161C;
static const u32 COL_PANEL      = 0xFF161B22;
static const u32 COL_PANEL2     = 0xFF1B212A;
static const u32 COL_ROW_ALT    = 0xFF181D25;
static const u32 COL_LINE       = 0xFF262D38;
static const u32 COL_SELECT     = 0xFF1E3A2C;
static const u32 COL_TEXT       = 0xFFECF0F4;
// DIM/FAINT um degrau mais claros (2026-12-24): fonte pequena + cor
// apagada borrava na TV ao ampliar o framebuffer 720p.
static const u32 COL_TEXT_DIM   = 0xFFB4BEC9;
static const u32 COL_TEXT_FAINT = 0xFF7D8896;
static const u32 COL_ACCENT     = 0xFF3DDC84;
static const u32 COL_ACCENT_DK  = 0xFF1F7A4A;
static const u32 COL_WARN       = 0xFFF2B84B;
static const u32 COL_ERROR      = 0xFFFF5F57;

enum Mode
{
    MODE_BROWSE,        // lista de arquivos
    MODE_FILEMENU,      // menu Y sobre o item (estilo Aurora)
    MODE_CONTENT,       // conteúdo do compactado
    MODE_CONTENTMENU,   // menu sobre um item do conteúdo
    MODE_MENU,          // menu START
    MODE_DIALOG,
    MODE_PROGRESS,
    MODE_RESULT,
    MODE_PLAYER,        // tocando MP3
    MODE_TEXT,          // vendo/editando texto (.txt/.log/.ini/.cfg)
    MODE_ABOUT
};
enum DialogKind { DLG_NONE, DLG_EXTRACT, DLG_EXIT, DLG_CANCEL, DLG_MESSAGE, DLG_DELETE, DLG_LAUNCH, DLG_CEL_COPY, DLG_CEL_SEND, DLG_TEXT_SAVE, DLG_TEXT_EXIT, DLG_MOVE };

// Índices das unidades (abas LB/RB)
enum { DRIVE_DISCO = 5, DRIVE_CELULAR = 6 };

// Ações do menu Y (e do menu do conteúdo)
enum CtxAction
{
    CTX_EXECUTE,        // Executar (.xex / jogo GOD)
    CTX_PLAY,           // Tocar (MP3)
    CTX_OPEN_TEXT,      // Abrir texto (.txt/.log/.ini/.cfg)
    CTX_OPEN,           // Abrir (pasta)
    CTX_VIEW,           // Ver conteúdo (compactado)
    CTX_EXTRACT,        // Extrair...
    CTX_EXTRACT_HERE,   // Extrair aqui
    CTX_TEST,           // Testar arquivo (só ZIP, v6)
    CTX_COPY,           // Copiar
    CTX_CUT,            // Recortar (mover sem copiar)
    CTX_PASTE,          // Colar aqui
    CTX_RENAME,         // Renomear
    CTX_DELETE,         // Excluir
    CTX_NEW_FOLDER,     // Nova pasta (unidade gravável do Xbox)
    CTX_NEW_TEXT,       // Novo arquivo de texto (.txt)
    CTX_REFRESH,        // Atualizar
    CTX_EXTRACT_ONE,    // Extrair este arquivo/pasta (conteúdo)
    CTX_EXTRACT_ALL,    // Extrair tudo (conteúdo)
    CTX_CEL_COPY,       // Copiar para o Xbox... (aba Celular)
    CTX_CEL_SEND,       // Enviar para o celular (aba do Xbox)
    CTX_CEL_HERE        // Copiar/enviar para esta pasta (destino escolhido)
};

struct CtxItem
{
    CtxAction   action;
    std::string label;   // pode trazer a quantidade ("Excluir 3 itens")
};

// Monta os itens do menu Y para o tipo de item. hasSelection=false é a
// pasta vazia (só Colar aqui/Atualizar). canWrite = unidade gravável do
// Xbox (HD interno/USB): libera Recortar e criar pasta/.txt; Disco,
// Pasta do app e aba Celular ficam sem. Função pura, testável.
std::vector<CtxItem> BuildContextMenu(bool hasSelection, bool isDir, ArcType arc, bool hasClipboard,
                                      ItemKind kind = KIND_OTHER,
                                      bool onCelular = false, bool celReady = false,
                                      bool pendingHere = false,
                                      bool canWrite = false,
                                      int markedCount = 0);

// Tempo na tela: relógio do progresso ("03:24", "1:02:03") e duração
// total do resultado ("12s", "14min 03s", "1h 02min 03s"). Puras.
std::string App_FormatElapsed(unsigned ms);
std::string App_FormatDuration(unsigned ms);

struct Drive
{
    const char* root;      // "Hdd:\"
    const char* label;     // "HD interno"
    bool        available;
    u64         freeBytes, totalBytes;
};

struct FileItem
{
    std::string name;
    std::string fullPath;
    bool        isDir;
    u64         size;
    u64         mtime;
    ArcType     arc;
    int         splitPart;               // v4: parte do dividido (1, 2...), 0 = arquivo único
    ItemKind    kind;                    // v3: xex/god/mp3
    GodInfo     god;                     // válido se kind == KIND_GOD
    u32         celHandle;               // v7: handle MTP (aba Celular)
    FileItem() : isDir(false), size(0), mtime(0), arc(ARC_NONE), splitPart(0),
                 kind(KIND_OTHER), celHandle(0) {}
};

struct App
{
    Mode        mode;
    Drive       drives[7];
    int         numDrives;
    int         drive;
    std::string path;                    // pasta atual, ex. "Hdd:\Downloads"
    std::vector<FileItem> items;
    int         sel, scroll;
    bool        listError;

    // diálogo
    DialogKind  dialog;
    int         dialogSel;               // botão destacado
    std::string dialogTitle, dialogText;
    std::string extractTarget;           // proposta "<pasta>\<nome>"
    std::string extractOnly;             // item único do conteúdo ("" = tudo)
    FileItem    extractItem;             // compactado sendo extraído
    bool        extractFromContent;      // voltar ao conteúdo ao cancelar/concluir?

    // menu START e menu Y
    int         menuSel;
    std::vector<CtxItem> ctxItems;
    int         ctxSel;

    // seleção múltipla com X (só na pasta/aba atual; limpa ao trocar)
    std::vector<FileItem> marked;

    // copiar/recortar/colar (1 ou vários itens marcados)
    std::string clipPath;                // 1ª origem copiada/recortada ("" = nada)
    std::string clipName;                // nome, ou "N itens"
    bool        clipIsDir;
    bool        clipCut;                 // true = recortado (mover), false = copiado
    std::vector<FileItem> clipItems;

    // lote em andamento (copiar/mover/excluir/celular, um item por vez)
    int         batchKind;               // 0 nada, 1 copiar, 2 mover, 3 excluir,
                                         // 4 celular->Xbox, 5 Xbox->celular
    std::vector<FileItem> batchItems;
    size_t      batchIndex;
    std::string batchDestDir;            // pasta destino (Xbox)
    u32         batchDestHandle;         // pasta destino (celular)
    std::string batchDestName;
    unsigned    batchStartMs;
    u64         batchBytesDone;          // já concluídos (sem o item atual)
    int         batchFilesDone;
    int         batchOk, batchFailed;
    bool        batchRenamed, batchCancelled;
    std::string batchFirstError;
    std::vector<FileItem> batchRemaining; // recortados que não moveram

    // conteúdo do compactado
    FileItem    contentItem;
    ListJob*    listJob;
    std::vector<ArcEntry> contentEntries;
    std::string contentError;
    bool        contentLoading;
    int         contentSel, contentScroll;
    u64         contentTotal;            // soma dos tamanhos descompactados
    int         contentFiles;

    // executar (v3): item aguardando confirmação no diálogo
    FileItem    launchItem;
    std::string launchPath;              // .xex ou header do container GOD

    // player MP3 (v3)
    Mp3Player*  player;
    FileItem    playerItem;

    // texto (visualizador/editor por linha)
    TextDoc     textDoc;
    std::vector<TextDisplayLine> textDisplay;
    int         textSel;                 // linha lógica selecionada
    int         textScroll;              // primeira linha de exibição
    bool        textDirty;               // alterações não salvas
    bool        textExitAfterSave;       // salvar e voltar à lista
    void*       textEditThread;          // teclado em thread, como renomear
    volatile bool textEditDone;
    bool        textEditOk, textEditInsert;
    int         textEditLine;
    std::string textEditResult;
    Mode        messageReturn;           // para onde o DLG_MESSAGE volta

    // renomear (teclado na tela roda em thread, como a senha)
    void*       renameThread;
    volatile bool renameDone;
    bool        renameOk;
    std::string renamePath, renameOldName, renameNewName;

    // criar pasta/.txt (teclado na tela em thread, como renomear)
    void*       createThread;
    volatile bool createDone;
    bool        createOk, createIsDir;
    std::string createDir, createName;

    // trabalhos / resultado
    ExtractJob* job;
    FileJob*    fileJob;
    bool        resultOk, resultCancelled;
    unsigned    resultDurationMs;        // tempo total mostrado no resultado
    std::string resultTitle, resultText, resultDir;
    Mode        resultReturn;            // para onde o B do resultado volta

    // v7: aba Celular (plugin MKUSB) e as duas localizações
    int         xboxDrive;               // última aba do Xbox usada
    std::string xboxPath;                // última pasta do Xbox (destino)
    std::vector<u32>         celStackHandle;   // pilha de pastas do celular
    std::vector<std::string> celStackPath;     // "Download/Xbox 360"
    FileItem    celItem;                 // arquivo aguardando destino
    std::vector<FileItem> celBatchItems; // marcados aguardando destino
    int         celBatchSkipped;         // pastas/>4 GB fora do envio
    bool        celPendingCopy;          // escolher pasta no Xbox p/ copiar
    bool        celPendingSend;          // escolher pasta no celular p/ enviar
    std::string celSendSrc, celSendName; // arquivo do Xbox aguardando pasta
    u64         celSendSize;
    bool        celOpActive, celOpSend, celOpCancel;
    std::string celOpName, celOpDest, celOpStartMsg;
    unsigned    celOpStartMs, celLastPoll;
    u32         celOpSeq;

    // aviso rápido (toast)
    std::string toast;
    unsigned    toastTime;
    u32         toastColor;

    // entrada
    unsigned    prevButtons;
    int         repeatDir;
    unsigned    repeatAt;
    unsigned    now;
    unsigned    lastDriveCheck;
    bool        exitRequested;
};

extern App g_app;

void App_Init();
void App_Update(const PadState& pad, unsigned nowMs);
void App_Draw(Canvas& c);
bool App_ExitRequested();
void App_Shutdown();

// Ui.cpp
void Ui_Draw(Canvas& c, App& a);
int  Ui_VisibleRows();
int  Ui_ContentRows();
int  Ui_TextRows();
int  Ui_TextWidth();

// Ajudantes do App.cpp usados pelo Ui.cpp
const FileItem* App_Selected();
std::string     App_DestinationFor(const FileItem& it);
std::string     App_CelCopyDest();  // destino validado p/ copiar do celular
const char*     App_MenuItem(int i);
int             App_MenuCount();
