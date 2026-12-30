// App.cpp - navegação, unidades, diálogos, menu Y (estilo Aurora),
// conteúdo do compactado, copiar/colar/excluir/renomear e o ciclo dos
// trabalhos (extração e arquivos). Interface em pt-BR.
//
// Controles: A abre pasta / vê o conteúdo do compactado; Y abre o menu de
// opções do item (ou dos itens marcados); X marca/desmarca o item para
// seleção múltipla (extrair aqui continua no menu Y); B limpa a seleção
// ou volta/cancela; LB/RB troca de unidade; START menu; BACK sai.
#include "App.h"
#include "Sound.h"
#include <string.h>
#include <ctype.h>
#include <algorithm>

App g_app;

static const char* kMenuItems[] = { "Procurar unidades de novo", "Sons da interface", "Sobre o MKZip", "Sair para a Dash" };
static const int   kMenuCount = 4;

// ------------------------------------------------------------------ menu Y

std::vector<CtxItem> BuildContextMenu(bool hasSelection, bool isDir, ArcType arc, bool hasClipboard,
                                      ItemKind kind, bool onCelular, bool celReady,
                                      bool pendingHere, bool canWrite,
                                      int markedCount)
{
    std::vector<CtxItem> v;
    if (onCelular)
    {
        // Aba Celular: abrir pasta, copiar arquivo(s) para o Xbox, ou
        // concluir um envio escolhendo esta pasta como destino.
        if (markedCount > 0)
        {
            char b[64];
            StrFormat(b, sizeof(b), "Copiar %d itens para o Xbox...", markedCount);
            v.push_back(CtxItem()), v.back().action = CTX_CEL_COPY, v.back().label = b;
            v.push_back(CtxItem()), v.back().action = CTX_REFRESH, v.back().label = "Atualizar";
            return v;
        }
        if (pendingHere)
            v.push_back(CtxItem()), v.back().action = CTX_CEL_HERE,
                v.back().label = "Enviar para esta pasta";
        if (hasSelection && isDir)
            v.push_back(CtxItem()), v.back().action = CTX_OPEN, v.back().label = "Abrir";
        if (hasSelection && !isDir)
            v.push_back(CtxItem()), v.back().action = CTX_CEL_COPY,
                v.back().label = "Copiar para o Xbox...";
        v.push_back(CtxItem()), v.back().action = CTX_REFRESH, v.back().label = "Atualizar";
        return v;
    }
    if (pendingHere)
        v.push_back(CtxItem()), v.back().action = CTX_CEL_HERE,
            v.back().label = "Copiar do celular para aqui";
    if (markedCount > 0)
    {
        // Com seleção marcada, o Y é das ações em lote (sem renomear/
        // extrair/executar de um item só, para não confundir).
        char b[64];
        StrFormat(b, sizeof(b), "Copiar %d itens", markedCount);
        v.push_back(CtxItem()), v.back().action = CTX_COPY, v.back().label = b;
        if (canWrite)
        {
            StrFormat(b, sizeof(b), "Recortar %d itens", markedCount);
            v.push_back(CtxItem()), v.back().action = CTX_CUT, v.back().label = b;
        }
        if (hasClipboard)
            v.push_back(CtxItem()), v.back().action = CTX_PASTE, v.back().label = "Colar aqui";
        if (celReady)
        {
            StrFormat(b, sizeof(b), "Enviar %d itens para o celular", markedCount);
            v.push_back(CtxItem()), v.back().action = CTX_CEL_SEND, v.back().label = b;
        }
        StrFormat(b, sizeof(b), "Excluir %d itens", markedCount);
        v.push_back(CtxItem()), v.back().action = CTX_DELETE, v.back().label = b;
        v.push_back(CtxItem()), v.back().action = CTX_REFRESH, v.back().label = "Atualizar";
        return v;
    }
    if (hasSelection && (kind == KIND_XEX || kind == KIND_GOD))
        v.push_back(CtxItem()), v.back().action = CTX_EXECUTE, v.back().label = "Executar";
    if (hasSelection && kind == KIND_MP3)
        v.push_back(CtxItem()), v.back().action = CTX_PLAY, v.back().label = "Tocar";
    if (hasSelection && kind == KIND_TEXT)
        v.push_back(CtxItem()), v.back().action = CTX_OPEN_TEXT, v.back().label = "Abrir texto";
    if (hasSelection && isDir)
        v.push_back(CtxItem()), v.back().action = CTX_OPEN, v.back().label = "Abrir";
    if (hasSelection && arc != ARC_NONE)
    {
        v.push_back(CtxItem()), v.back().action = CTX_VIEW, v.back().label = "Ver conteúdo";
        v.push_back(CtxItem()), v.back().action = CTX_EXTRACT, v.back().label = "Extrair...";
        v.push_back(CtxItem()), v.back().action = CTX_EXTRACT_HERE, v.back().label = "Extrair aqui";
        if (arc == ARC_ZIP)
            v.push_back(CtxItem()), v.back().action = CTX_TEST, v.back().label = "Testar arquivo";
    }
    if (hasSelection)
        v.push_back(CtxItem()), v.back().action = CTX_COPY, v.back().label = "Copiar";
    if (hasSelection && canWrite)
        v.push_back(CtxItem()), v.back().action = CTX_CUT, v.back().label = "Recortar";
    if (hasClipboard)
        v.push_back(CtxItem()), v.back().action = CTX_PASTE, v.back().label = "Colar aqui";
    if (hasSelection && !isDir && celReady)
        v.push_back(CtxItem()), v.back().action = CTX_CEL_SEND,
            v.back().label = "Enviar para o celular";
    if (hasSelection)
    {
        v.push_back(CtxItem()), v.back().action = CTX_RENAME, v.back().label = "Renomear";
        v.push_back(CtxItem()), v.back().action = CTX_DELETE, v.back().label = "Excluir";
    }
    if (canWrite)
    {
        v.push_back(CtxItem()), v.back().action = CTX_NEW_FOLDER, v.back().label = "Nova pasta";
        v.push_back(CtxItem()), v.back().action = CTX_NEW_TEXT, v.back().label = "Novo arquivo de texto";
    }
    v.push_back(CtxItem()), v.back().action = CTX_REFRESH, v.back().label = "Atualizar";
    return v;
}

// ------------------------------------------------------------------ ajudantes

static void Toast(const std::string& text, u32 color = COL_TEXT)
{
    g_app.toast = text;
    g_app.toastTime = g_app.now;
    g_app.toastColor = color;
}

static void ClearMarked() { g_app.marked.clear(); }

// X na lista: marca/desmarca 1 por 1. Na aba Celular só arquivo (pasta
// do celular não copia inteira); no Xbox pasta também marca.
static void ToggleMarked(const FileItem& it)
{
    for (size_t i = 0; i < g_app.marked.size(); ++i)
        if (g_app.marked[i].fullPath == it.fullPath &&
            g_app.marked[i].celHandle == it.celHandle)
        {
            g_app.marked.erase(g_app.marked.begin() + i);
            return;
        }
    g_app.marked.push_back(it);
}

static std::string ItemsLabel(int n)
{
    char b[48];
    StrFormat(b, sizeof(b), n == 1 ? "1 item" : "%d itens", n);
    return b;
}

static void ClearClipboard()
{
    g_app.clipPath.clear();
    g_app.clipName.clear();
    g_app.clipItems.clear();
    g_app.clipCut = false;
}

static void StartBatch(int kind, const std::vector<FileItem>& items,
                       const std::string& destDir, u32 destHandle,
                       const std::string& destName);
static bool BatchAdvance();
static void BatchFinish();

static void SetClipboard(const std::vector<FileItem>& items, bool cut)
{
    g_app.clipItems = items;
    g_app.clipPath = items.empty() ? std::string() : items[0].fullPath;
    g_app.clipName = items.size() == 1 ? items[0].name
                                       : ItemsLabel((int)items.size());
    g_app.clipIsDir = !items.empty() && items[0].isDir;
    g_app.clipCut = cut;
}

static int NaturalCompare(const std::string& a, const std::string& b)
{
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size())
    {
        if (isdigit((unsigned char)a[i]) && isdigit((unsigned char)b[j]))
        {
            size_t i2 = i, j2 = j;
            while (i2 < a.size() && a[i2] == '0') ++i2;
            while (j2 < b.size() && b[j2] == '0') ++j2;
            size_t ie = i2, je = j2;
            while (ie < a.size() && isdigit((unsigned char)a[ie])) ++ie;
            while (je < b.size() && isdigit((unsigned char)b[je])) ++je;
            if (ie - i2 != je - j2) return (ie - i2) < (je - j2) ? -1 : 1;
            int c = a.compare(i2, ie - i2, b, j2, je - j2);
            if (c) return c;
            i = ie; j = je;
            continue;
        }
        int ca = tolower((unsigned char)a[i]), cb = tolower((unsigned char)b[j]);
        if (ca != cb) return ca < cb ? -1 : 1;
        ++i; ++j;
    }
    return (int)(a.size() - i) - (int)(b.size() - j);
}

static bool ItemLess(const FileItem& a, const FileItem& b)
{
    if (a.isDir != b.isDir) return a.isDir;
    return NaturalCompare(a.name, b.name) < 0;
}

static bool AtDriveRoot()
{
    return g_app.path == g_app.drives[g_app.drive].root;
}

static bool OnCelular() { return g_app.drive == DRIVE_CELULAR; }

static std::string CelDisplayPath()
{
    std::string caminho = g_app.celStackPath.empty() ? std::string()
                                                     : g_app.celStackPath.back();
    std::string out = "Celular:\\";
    for (size_t i = 0; i < caminho.size(); ++i)
        out += caminho[i] == '/' ? '\\' : caminho[i];
    return out;
}

static void LoadCelularItems(const std::string& selectName = std::string())
{
    const CelState& st = Celular_State();
    g_app.items.clear();
    g_app.listError = false;
    g_app.path = CelDisplayPath();
    if (st.valid && (st.fase == CEL_PRONTO || st.fase == CEL_COPIANDO ||
                     st.fase == CEL_ERRO))
    {
        for (size_t i = 0; i < st.itens.size(); ++i)
        {
            FileItem it;
            it.name = st.itens[i].name;
            it.fullPath = PathJoin(g_app.path, it.name);
            it.isDir = st.itens[i].isDir;
            it.size = st.itens[i].size;
            it.celHandle = st.itens[i].handle;
            it.arc = it.isDir ? ARC_NONE : DetectArchiveType(it.name);
            if (!it.isDir && it.arc == ARC_NONE)
            {
                if (EndsWithNoCase(it.name, ".mp3")) it.kind = KIND_MP3;
                else if (EndsWithNoCase(it.name, ".xex")) it.kind = KIND_XEX;
            }
            g_app.items.push_back(it);
        }
        std::sort(g_app.items.begin(), g_app.items.end(), ItemLess);
    }
    g_app.sel = 0;
    for (size_t i = 0; !selectName.empty() && i < g_app.items.size(); ++i)
        if (g_app.items[i].name == selectName) { g_app.sel = (int)i; break; }
    g_app.scroll = 0;
}

static void UpdateFreeSpace(int d)
{
    Drive& dr = g_app.drives[d];
    dr.freeBytes = dr.totalBytes = 0;
    if (d == DRIVE_CELULAR)
    {
        dr.freeBytes = Celular_State().livreBytes;
        dr.totalBytes = Celular_State().capacidadeBytes;
    }
    else if (dr.available) Plat::FreeSpace(dr.root, &dr.freeBytes, &dr.totalBytes);
}

static void LoadDir(const std::string& selectName = std::string())
{
    if (OnCelular()) { LoadCelularItems(selectName); return; }
    std::vector<DirEntry> entries;
    g_app.items.clear();
    g_app.listError = !Plat::ListDir(g_app.path, entries);
    for (size_t i = 0; i < entries.size(); ++i)
    {
        FileItem it;
        it.name = entries[i].name;
        it.fullPath = PathJoin(g_app.path, it.name);
        it.isDir = entries[i].isDir;
        it.size = entries[i].size;
        it.mtime = entries[i].mtime;
        it.arc = it.isDir ? ARC_NONE : DetectArchiveType(it.name);
        it.splitPart = it.isDir ? 0 : SplitPartNumber(it.name);
        it.kind = it.arc != ARC_NONE ? KIND_OTHER
                                     : DetectItemKind(it.name, it.fullPath, it.isDir, &it.god);
        g_app.items.push_back(it);
    }
    std::sort(g_app.items.begin(), g_app.items.end(), ItemLess);

    g_app.sel = 0;
    for (size_t i = 0; !selectName.empty() && i < g_app.items.size(); ++i)
        if (g_app.items[i].name == selectName) { g_app.sel = (int)i; break; }
    g_app.scroll = 0;
    int vis = Ui_VisibleRows();
    if (g_app.sel >= vis) g_app.scroll = g_app.sel - vis / 2;
}

static void SelectDrive(int d)
{
    ClearMarked();
    // Só HD/USB são destino de cópia (lista branca do plugin);
    // Disco/Pasta do app não viram destino lembrado.
    if (g_app.drive >= 0 && g_app.drive <= 3)
    {
        g_app.xboxDrive = g_app.drive;
        g_app.xboxPath = g_app.path;
    }
    g_app.drive = d;
    if (d == DRIVE_CELULAR)
    {
        if (g_app.celStackHandle.empty())
        {
            g_app.celStackHandle.push_back(0xFFFFFFFFu);
            g_app.celStackPath.push_back(std::string());
        }
        Celular_Poll();
        if (Celular_Ready() &&
            Celular_State().pastaHandle != g_app.celStackHandle.back())
            Celular_Listar(g_app.celStackHandle.back(), g_app.celStackPath.back());
        UpdateFreeSpace(d);
        LoadCelularItems();
        return;
    }
    g_app.path = g_app.drives[d].root;
    UpdateFreeSpace(d);
    LoadDir();
}

static void RefreshDrives(bool announce)
{
    for (int d = 0; d < g_app.numDrives; ++d)
    {
        if (d == DRIVE_CELULAR) { g_app.drives[d].available = true; continue; }
        bool isDir = false;
        bool now = Plat::Exists(g_app.drives[d].root, &isDir);
        if (announce && now != g_app.drives[d].available)
        {
            std::string msg = std::string(g_app.drives[d].label) + (now ? " conectado" : " desconectado");
            // "HD interno conectado", "USB 1 desconectado", "Disco desconectado"
            if (d == DRIVE_DISCO) msg = std::string(g_app.drives[d].label) + (now ? " inserido" : " ejetado");
            Toast(msg, now ? COL_ACCENT : COL_WARN);
        }
        g_app.drives[d].available = now;
    }
    if (!g_app.drives[g_app.drive].available && g_app.drive != DRIVE_DISCO && !OnCelular())
    {
        for (int d = 0; d < g_app.numDrives; ++d)
            if (g_app.drives[d].available) { SelectDrive(d); return; }
        g_app.items.clear();
    }
    // Na aba Disco: se um disco foi inserido, lista o conteúdo dele.
    if (g_app.drive == DRIVE_DISCO && g_app.drives[DRIVE_DISCO].available && g_app.items.empty() &&
        g_app.path == g_app.drives[5].root)
        LoadDir();
}

static void CycleDrive(int dir)
{
    for (int step = 1; step < g_app.numDrives; ++step)
    {
        int d = (g_app.drive + dir * step + g_app.numDrives * 2) % g_app.numDrives;
        if (g_app.drives[d].available || d == DRIVE_DISCO || d == DRIVE_CELULAR) { SelectDrive(d); return; }
    }
    Toast("Nenhuma outra unidade encontrada " CH_DASH " conecte um USB e aperte Y", COL_TEXT_DIM);
}

const FileItem* App_Selected()
{
    if (g_app.sel < 0 || g_app.sel >= (int)g_app.items.size()) return 0;
    return &g_app.items[g_app.sel];
}

std::string App_DestinationFor(const FileItem& it)
{
    std::string stem = FatxSafeName(StripArchiveExt(it.name), 0);
    bool renamed = false;
    return UniqueDestPath(g_app.path, stem, &renamed);
}

static void OpenDialog(DialogKind k)
{
    g_app.dialog = k;
    g_app.dialogSel = 0;
    g_app.mode = MODE_DIALOG;
}

static void ShowMessage(const std::string& title, const std::string& text)
{
    g_app.dialogTitle = title;
    g_app.dialogText = text;
    g_app.messageReturn = MODE_BROWSE;
    OpenDialog(DLG_MESSAGE);
}

// Mensagem que volta para a tela de texto ao fechar.
static void ShowTextMessage(const std::string& title, const std::string& text)
{
    ShowMessage(title, text);
    g_app.messageReturn = MODE_TEXT;
    Sound_Play(SND_ERROR);
}

std::string App_FormatElapsed(unsigned ms)
{
    unsigned s = ms / 1000;
    char b[32];
    if (s < 3600) StrFormat(b, sizeof(b), "%02u:%02u", s / 60, s % 60);
    else StrFormat(b, sizeof(b), "%u:%02u:%02u", s / 3600, (s / 60) % 60, s % 60);
    return b;
}

std::string App_FormatDuration(unsigned ms)
{
    unsigned s = ms / 1000;
    char b[40];
    if (s < 60) StrFormat(b, sizeof(b), "%us", s);
    else if (s < 3600) StrFormat(b, sizeof(b), "%umin %02us", s / 60, s % 60);
    else StrFormat(b, sizeof(b), "%uh %02umin %02us",
                   s / 3600, (s / 60) % 60, s % 60);
    return b;
}

static std::string Duration(unsigned ms) { return App_FormatDuration(ms); }

// Dividido bruto (v4): tocar numa parte .002/.003... abre pela .001, que é
// quem enxerga o conjunto inteiro. Devolve o item resolvido, ou false com
// aviso se a .001 não estiver na pasta.
static bool ResolveSplitItem(const FileItem& it, FileItem& out)
{
    out = it;
    if (it.splitPart <= 1) return true;
    std::string first = SplitFirstPartPath(it.fullPath);
    bool isDir = false;
    if (!Plat::Exists(first, &isDir) || isDir)
    {
        ShowMessage("Falta a primeira parte",
                    "Este arquivo é dividido em partes (.001, .002...) e a primeira "
                    "parte, " + PathName(first) + ", não está nesta pasta. Copie "
                    "todas as partes para a mesma pasta e abra pela .001.");
        return false;
    }
    out.name = PathName(first);
    out.fullPath = first;
    out.splitPart = 1;
    void* h = Plat::FileOpenRead(first);
    if (h) { out.size = (u64)Plat::FileSize(h); Plat::FileClose(h); }
    return true;
}

// ------------------------------------------------------------------ trabalhos

// v6: "Testar arquivo" — verifica a integridade sem extrair nada.
static void StartTest(const FileItem& it)
{
    FileItem resolved;
    if (!ResolveSplitItem(it, resolved)) return;
    g_app.job = Job_StartTest(resolved.fullPath, resolved.arc);
    g_app.mode = MODE_PROGRESS;
    g_app.dialog = DLG_NONE;
}

static void StartExtraction(const std::string& outDir)
{
    g_app.job = Job_Start(g_app.extractItem.fullPath, outDir, g_app.extractItem.arc,
                          g_app.extractOnly);
    g_app.mode = MODE_PROGRESS;
    g_app.dialog = DLG_NONE;
}

// Abre o diálogo "Extrair" (nova pasta / aqui). onlyEntry "" = tudo.
static void OpenExtractDialog(const FileItem& it, const std::string& onlyEntry,
                              bool fromContent, bool hereFirst)
{
    FileItem resolved;
    if (!ResolveSplitItem(it, resolved)) return;
    g_app.extractItem = resolved;
    g_app.extractOnly = onlyEntry;
    g_app.extractFromContent = fromContent;
    g_app.extractTarget = App_DestinationFor(resolved);
    OpenDialog(DLG_EXTRACT);
    if (hereFirst) g_app.dialogSel = 1;      // "Aqui" destacado
}

static void ReloadKeepingSelection()
{
    UpdateFreeSpace(g_app.drive);
    std::string keep = App_Selected() ? App_Selected()->name : std::string();
    int keepSel = g_app.sel, keepScroll = g_app.scroll;
    LoadDir(keep);
    if (keep.empty())
    {
        g_app.sel = keepSel;
        g_app.scroll = keepScroll;
        int n = (int)g_app.items.size();
        if (g_app.sel >= n) g_app.sel = n > 0 ? n - 1 : 0;
        if (g_app.scroll > g_app.sel) g_app.scroll = g_app.sel;
        if (g_app.scroll < 0) g_app.scroll = 0;
    }
}

static void FinishExtractJob()
{
    ExtractJob* j = g_app.job;
    char b[1024];
    g_app.resultOk = j->success;
    g_app.resultCancelled = j->cancel;
    g_app.resultDurationMs = j->endMs - j->startMs;
    g_app.resultDir = j->outDir;
    g_app.resultReturn = MODE_BROWSE;
    std::string text;
    if (j->testOnly && j->success)
    {
        g_app.resultTitle = "Arquivo íntegro";
        StrFormat(b, sizeof(b), "%d %s (%s) verificados em %s. Nenhum dano encontrado.",
                  j->filesDone, j->filesDone == 1 ? "arquivo" : "arquivos",
                  FormatBytes(j->bytesDone).c_str(),
                  Duration(j->endMs - j->startMs).c_str());
        text = b;
    }
    else if (j->testOnly && j->cancel)
    {
        g_app.resultTitle = "Teste cancelado";
        StrFormat(b, sizeof(b), "%d de %d arquivos foram verificados antes do cancelamento.",
                  j->filesDone, j->filesTotal);
        text = b;
    }
    else if (j->testOnly)
    {
        g_app.resultTitle = "Arquivo danificado";
        text = Job_Error(j);
        if (!text.empty() && text[text.size() - 1] != '.') text += ".";
        StrFormat(b, sizeof(b), " %d de %d arquivos estavam íntegros.",
                  j->filesDone, j->filesTotal);
        text += b;
    }
    else if (j->success)
    {
        g_app.resultTitle = "Extração concluída";
        StrFormat(b, sizeof(b), "%d %s (%s) %s em %s.", j->filesDone,
                  j->filesDone == 1 ? "arquivo" : "arquivos",
                  FormatBytes(j->bytesDone).c_str(),
                  j->filesDone == 1 ? "extraído" : "extraídos",
                  Duration(j->endMs - j->startMs).c_str());
        text = b;
    }
    else if (j->cancel)
    {
        g_app.resultTitle = "Extração cancelada";
        if (j->filesTotal > 0)
            StrFormat(b, sizeof(b), "%d de %d arquivos foram extraídos antes do cancelamento.",
                      j->filesDone, j->filesTotal);
        else
            StrFormat(b, sizeof(b), "%d arquivos foram extraídos antes do cancelamento.", j->filesDone);
        text = b;
    }
    else
    {
        g_app.resultTitle = "A extração falhou";
        text = Job_Error(j);
        if (!text.empty() && text[text.size() - 1] != '.') text += ".";
        if (j->filesDone > 0)
        {
            StrFormat(b, sizeof(b), " %d arquivos foram extraídos antes do erro.", j->filesDone);
            text += b;
        }
    }
    if (j->renamed > 0)
    {
        StrFormat(b, sizeof(b), "\n%d %s renomeado%s para caber nas regras de nome do Xbox (42 caracteres, sem caracteres especiais).",
                  j->renamed, j->renamed == 1 ? "nome foi" : "nomes foram",
                  j->renamed == 1 ? "" : "s");
        text += b;
    }
    if (j->skipped > 0)
    {
        StrFormat(b, sizeof(b), "\n%d %s pulado%s (links, caminhos inseguros ou compressão sem suporte).",
                  j->skipped, j->skipped == 1 ? "item foi" : "itens foram",
                  j->skipped == 1 ? "" : "s");
        text += b;
    }
    g_app.resultText = text;
    Log_Operation(j->testOnly ? "testar" : "extrair",
                  PathName(j->archivePath), j->filesDone, j->bytesDone,
                  j->endMs - j->startMs,
                  j->success ? "ok" : j->cancel ? "cancelado" : "erro");
    Sound_Play(j->success ? SND_DONE : j->cancel ? SND_BACK : SND_ERROR);
    Job_Free(j);
    g_app.job = 0;
    g_app.mode = MODE_RESULT;
    ReloadKeepingSelection();
}

// ---------------------------------------------------------- v7: celular

// Destino da cópia do celular, validado: se a pasta lembrada não
// existe ou é um USB ausente, cai para Hdd:\Downloads (criada na
// hora, fora da pasta do app) em vez de tentar destino inexistente.
std::string App_CelCopyDest()
{
    std::string cand = g_app.xboxPath;
    if (!cand.empty())
    {
        int d = -1;
        for (int i = 0; i < 4 && i < g_app.numDrives; ++i)
        {
            std::string root = g_app.drives[i].root;   // "Hdd:\", "Usb0:\"...
            std::string prefix = root.substr(0, root.size() - 1);  // "Hdd:"
            if (cand.compare(0, prefix.size(), prefix) == 0) { d = i; break; }
        }
        bool isDir = false;
        if (d >= 0 && g_app.drives[d].available &&
            Plat::Exists(cand, &isDir) && isDir)
            return cand;
    }
    Plat::CreateDir("Hdd:\\Downloads");
    bool isDir = false;
    if (Plat::Exists("Hdd:\\Downloads", &isDir) && isDir)
        return "Hdd:\\Downloads";
    return "Hdd:\\";
}

static bool StartCelCopyItem(const FileItem& it, const std::string& destDir)
{
    g_app.celItem = it;
    g_app.celOpSeq = Celular_Copiar(it.celHandle, it.size, it.name, destDir);
    if (!g_app.celOpSeq)
    {
        if (!g_app.batchKind)
            ShowMessage("Copiar do celular",
                        "Não foi possível falar com o plugin MKUSB. Confira se ele está no launch.ini e reinicie o Xbox.");
        return false;
    }
    g_app.celOpActive = true;
    g_app.celOpSend = false;
    g_app.celOpCancel = false;
    g_app.celOpName = it.name;
    g_app.celOpDest = destDir;
    g_app.celOpStartMsg = Celular_State().mensagem;
    g_app.celOpStartMs = g_app.now;
    g_app.celPendingCopy = false;
    g_app.dialog = DLG_NONE;
    g_app.mode = MODE_PROGRESS;
    return true;
}

static void StartCelCopy(const std::string& destDir)
{
    if (!g_app.celBatchItems.empty())
    {
        std::vector<FileItem> items = g_app.celBatchItems;
        g_app.celBatchItems.clear();
        StartBatch(4, items, destDir, 0, destDir);
        return;
    }
    StartCelCopyItem(g_app.celItem, destDir);
}

static bool StartCelSendItem(const FileItem& it, u32 pastaHandle,
                             const std::string& pastaNome)
{
    g_app.celSendSrc = it.fullPath;
    g_app.celSendName = it.name;
    g_app.celSendSize = it.size;
    g_app.celOpSeq = Celular_Enviar(pastaHandle, g_app.celSendName,
                                    g_app.celSendSize, g_app.celSendSrc);
    if (!g_app.celOpSeq)
    {
        if (!g_app.batchKind)
            ShowMessage("Enviar para o celular",
                        "Não foi possível falar com o plugin MKUSB. Confira se ele está no launch.ini e reinicie o Xbox.");
        return false;
    }
    g_app.celOpActive = true;
    g_app.celOpSend = true;
    g_app.celOpCancel = false;
    g_app.celOpName = g_app.celSendName;
    g_app.celOpDest = pastaNome;
    g_app.celOpStartMsg = Celular_State().mensagem;
    g_app.celOpStartMs = g_app.now;
    g_app.celPendingSend = false;
    g_app.dialog = DLG_NONE;
    g_app.mode = MODE_PROGRESS;
    return true;
}

static void StartCelSend(u32 pastaHandle, const std::string& pastaNome)
{
    if (!g_app.celBatchItems.empty())
    {
        std::vector<FileItem> items = g_app.celBatchItems;
        g_app.celBatchItems.clear();
        StartBatch(5, items, std::string(), pastaHandle, pastaNome);
        return;
    }
    FileItem it;
    it.name = g_app.celSendName;
    it.fullPath = g_app.celSendSrc;
    it.size = g_app.celSendSize;
    StartCelSendItem(it, pastaHandle, pastaNome);
}

// ---------------------------------------------------------- lote (X)
// Um item por vez, reaproveitando FileJob e a operação do celular.
// Cancelar para o lote; erro num item não impede os outros (menos
// cancelar). Colisão continua virando "nome (2)" dentro do FileJob.
static void StartBatch(int kind, const std::vector<FileItem>& items,
                       const std::string& destDir, u32 destHandle,
                       const std::string& destName)
{
    g_app.batchKind = kind;
    g_app.batchItems = items;
    g_app.batchIndex = 0;
    g_app.batchDestDir = destDir;
    g_app.batchDestHandle = destHandle;
    g_app.batchDestName = destName;
    g_app.batchStartMs = g_app.now;
    g_app.batchBytesDone = 0;
    g_app.batchFilesDone = 0;
    g_app.batchOk = g_app.batchFailed = 0;
    g_app.batchRenamed = false;
    g_app.batchCancelled = false;
    g_app.batchFirstError.clear();
    g_app.batchRemaining.clear();
    ClearMarked();
    g_app.dialog = DLG_NONE;
    g_app.mode = MODE_PROGRESS;
    if (!BatchAdvance()) BatchFinish();
}

static bool BatchAdvance()
{
    while (g_app.batchIndex < g_app.batchItems.size())
    {
        const FileItem& it = g_app.batchItems[g_app.batchIndex];
        bool started = false;
        if (g_app.batchKind == 1)
        {
            g_app.fileJob = FileJob_StartCopy(it.fullPath, it.isDir, g_app.batchDestDir);
            started = true;
        }
        else if (g_app.batchKind == 2)
        {
            g_app.fileJob = FileJob_StartMove(it.fullPath, it.isDir, g_app.batchDestDir);
            started = true;
        }
        else if (g_app.batchKind == 3)
        {
            g_app.fileJob = FileJob_StartDelete(it.fullPath, it.isDir);
            started = true;
        }
        else if (g_app.batchKind == 4)
            started = StartCelCopyItem(it, g_app.batchDestDir);
        else if (g_app.batchKind == 5)
            started = StartCelSendItem(it, g_app.batchDestHandle, g_app.batchDestName);
        if (started) { g_app.mode = MODE_PROGRESS; return true; }
        g_app.batchFailed++;
        if (g_app.batchFirstError.empty())
            g_app.batchFirstError = "Não foi possível falar com o plugin MKUSB.";
        if (g_app.batchKind == 2) g_app.batchRemaining.push_back(it);
        g_app.batchIndex++;
    }
    return false;
}

static void BatchFinish()
{
    int kind = g_app.batchKind;
    int total = (int)g_app.batchItems.size();
    unsigned dur = g_app.now - g_app.batchStartMs;
    g_app.resultOk = g_app.batchFailed == 0 && !g_app.batchCancelled;
    g_app.resultCancelled = g_app.batchCancelled;
    g_app.resultDurationMs = dur;
    g_app.resultReturn = MODE_BROWSE;
    g_app.resultDir = (kind == 1 || kind == 2 || kind == 4)
                          ? g_app.batchDestDir : std::string();
    g_app.resultTitle = g_app.batchCancelled ? "Cancelado"
        : kind == 3 ? (g_app.batchFailed ? "Exclusão terminou com erro" : "Excluído")
        : kind == 2 ? (g_app.batchFailed ? "Mover terminou com erro" : "Movido")
        : kind == 5 ? (g_app.batchFailed ? "Envio terminou com erro" : "Envio concluído")
                    : (g_app.batchFailed ? "Cópia terminou com erro" : "Cópia concluída");
    char b[512];
    StrFormat(b, sizeof(b), "%d de %d itens concluídos (%s). Tempo total: %s.",
              g_app.batchOk, total, FormatBytes(g_app.batchBytesDone).c_str(),
              Duration(dur).c_str());
    std::string text = b;
    if (g_app.batchCancelled)
        text += "\nO que já tinha terminado ficou; o resto não foi mexido.";
    if (g_app.batchFailed > 0 && !g_app.batchFirstError.empty())
        text += "\n" + g_app.batchFirstError;
    if (g_app.batchRenamed)
        text += "\nAlgum nome ganhou \" (2)\" para não sobrescrever nada.";
    if (kind == 5 && g_app.celBatchSkipped > 0)
    {
        StrFormat(b, sizeof(b), "\n%d %s fora do envio (pasta ou maior que 4 GB).",
                  g_app.celBatchSkipped,
                  g_app.celBatchSkipped == 1 ? "item ficou" : "itens ficaram");
        text += b;
    }
    g_app.resultText = text;
    Log_Operation(kind == 3 ? "excluir (lote)"
                  : kind == 2 ? "mover (lote)"
                  : kind == 4 ? "copiar do celular (lote)"
                  : kind == 5 ? "enviar para o celular (lote)"
                              : "copiar (lote)",
                  total > 0 ? g_app.batchItems[0].name : std::string(),
                  total, g_app.batchBytesDone, dur,
                  g_app.batchCancelled ? "cancelado"
                  : g_app.batchFailed ? "erro" : "ok");
    Sound_Play(g_app.resultOk ? SND_DONE
               : g_app.batchCancelled ? SND_BACK : SND_ERROR);
    if (kind == 2)
    {
        if (g_app.batchRemaining.empty()) ClearClipboard();
        else SetClipboard(g_app.batchRemaining, true);
    }
    if (kind == 3 && !g_app.clipPath.empty())
    {
        for (size_t i = 0; i < g_app.batchItems.size(); ++i)
            if (PathIsInside(g_app.clipPath, g_app.batchItems[i].fullPath))
                ClearClipboard();
    }
    g_app.batchKind = 0;
    g_app.batchItems.clear();
    g_app.celBatchSkipped = 0;
    g_app.mode = MODE_RESULT;
    if (OnCelular()) LoadCelularItems();
    else ReloadKeepingSelection();
}

static void FinishCelOp(bool ok)
{
    const CelState& st = Celular_State();
    unsigned dur = g_app.now - g_app.celOpStartMs;
    u64 bytes = st.copiaTotal ? st.copiaTotal
                : (g_app.celOpSend ? g_app.celSendSize : g_app.celItem.size);
    if (g_app.batchKind == 4 || g_app.batchKind == 5)
    {
        if (ok)
        {
            g_app.batchOk++;
            g_app.batchBytesDone += bytes;
            g_app.batchFilesDone++;
        }
        else
        {
            g_app.batchFailed++;
            if (g_app.batchFirstError.empty())
                g_app.batchFirstError = st.mensagem.empty()
                    ? "O plugin não respondeu. Confira o cabo e tente de novo."
                    : st.mensagem;
        }
        g_app.celOpActive = false;
        g_app.batchIndex++;
        if (g_app.batchCancelled || !BatchAdvance()) BatchFinish();
        return;
    }
    g_app.resultOk = ok;
    g_app.resultDurationMs = dur;
    g_app.resultCancelled = g_app.celOpCancel && !ok;
    g_app.resultReturn = MODE_BROWSE;
    g_app.resultDir = g_app.celOpSend ? std::string() : g_app.celOpDest;
    g_app.resultTitle = ok ? (g_app.celOpSend ? "Envio concluído" : "Cópia concluída")
                        : g_app.celOpCancel ? "Cancelado"
                        : (g_app.celOpSend ? "O envio falhou" : "A cópia falhou");
    std::string text = st.mensagem;
    if (text.empty())
        text = ok ? (g_app.celOpName + " (" + FormatBytes(bytes) + ") em " +
                     Duration(dur) + ".")
                  : "O plugin não respondeu. Confira o cabo e tente de novo.";
    if (!st.mensagem.empty())
        text += "\nTempo total: " + Duration(dur) + ".";
    g_app.resultText = text;
    Log_Operation(g_app.celOpSend ? "enviar para o celular"
                                  : "copiar do celular",
                  g_app.celOpName, 1, bytes, dur,
                  ok ? "ok" : g_app.celOpCancel ? "cancelado" : "erro");
    Sound_Play(ok ? SND_DONE : g_app.celOpCancel ? SND_BACK : SND_ERROR);
    g_app.celOpActive = false;
    g_app.mode = MODE_RESULT;
    if (OnCelular()) LoadCelularItems();
    else ReloadKeepingSelection();
}

// Chamado a cada leitura nova do estado (poll de 200 ms).
static void CelularTick()
{
    const CelState& st = Celular_State();
    if (g_app.celOpActive)
    {
        bool confirmed = st.valid && st.pedidoConfirmado >= g_app.celOpSeq;
        if (confirmed && st.fase == CEL_ERRO)
            FinishCelOp(false);
        else if (confirmed && st.fase == CEL_PRONTO &&
                 st.mensagem != g_app.celOpStartMsg && !st.mensagem.empty())
            FinishCelOp(!g_app.celOpCancel);
        else if (g_app.now - g_app.celOpStartMs > 30000 && !confirmed)
            FinishCelOp(false);
        return;
    }
    if (OnCelular() && g_app.mode == MODE_BROWSE)
    {
        UpdateFreeSpace(DRIVE_CELULAR);
        LoadCelularItems(App_Selected() ? App_Selected()->name : std::string());
    }
}

static void FinishFileJob()
{
    FileJob* j = g_app.fileJob;
    if (g_app.batchKind >= 1 && g_app.batchKind <= 3)
    {
        if (j->success)
        {
            g_app.batchOk++;
            g_app.batchBytesDone += j->bytesDone;
            g_app.batchFilesDone += j->filesDone;
        }
        else
        {
            g_app.batchFailed++;
            if (g_app.batchFirstError.empty())
                g_app.batchFirstError = FileJob_Error(j);
            if (g_app.batchKind == 2 && !j->moveCopied &&
                g_app.batchIndex < g_app.batchItems.size())
                g_app.batchRemaining.push_back(g_app.batchItems[g_app.batchIndex]);
        }
        if (j->renamed) g_app.batchRenamed = true;
        FileJob_Free(j);
        g_app.fileJob = 0;
        g_app.batchIndex++;
        if (g_app.batchCancelled || !BatchAdvance()) BatchFinish();
        return;
    }
    char b[256];
    g_app.resultDurationMs = j->endMs - j->startMs;
    g_app.resultOk = j->success;
    g_app.resultCancelled = j->cancel;
    g_app.resultReturn = MODE_BROWSE;
    std::string text;
    if (j->op == FILEOP_COPY)
    {
        g_app.resultDir = PathParent(j->dstPath);
        if (j->success)
        {
            g_app.resultTitle = "Cópia concluída";
            StrFormat(b, sizeof(b), "%s copiado para %s (%s em %s).",
                      PathName(j->dstPath).c_str(), j->dstDir.c_str(),
                      FormatBytes(j->bytesDone).c_str(),
                      Duration(j->endMs - j->startMs).c_str());
            text = b;
            if (j->renamed)
                text += "\nO nome foi ajustado para não sobrescrever nada e caber nas regras do Xbox.";
        }
        else if (j->cancel)
        {
            g_app.resultTitle = "Cópia cancelada";
            StrFormat(b, sizeof(b), "%d de %d arquivos foram copiados antes do cancelamento. O arquivo parcial foi apagado.",
                      j->filesDone, j->filesTotal);
            text = b;
        }
        else
        {
            g_app.resultTitle = "A cópia falhou";
            text = FileJob_Error(j);
        }
    }
    else if (j->op == FILEOP_MOVE)
    {
        g_app.resultDir = PathParent(j->dstPath);
        if (j->success)
        {
            g_app.resultTitle = "Movido";
            StrFormat(b, sizeof(b), "%s movido para %s (%s em %s).",
                      PathName(j->dstPath).c_str(), j->dstDir.c_str(),
                      FormatBytes(j->bytesDone).c_str(),
                      Duration(j->endMs - j->startMs).c_str());
            text = b;
            if (j->renamed)
                text += "\nO nome foi ajustado para não sobrescrever nada e caber nas regras do Xbox.";
        }
        else if (j->cancel && !j->moveCopied)
        {
            g_app.resultTitle = "Mover cancelado";
            text = "Nada foi apagado: " + PathName(j->srcPath) +
                   " continua onde estava.";
        }
        else
        {
            g_app.resultTitle = "Não foi possível mover";
            text = FileJob_Error(j);
            if (j->moveCopied)
                text += "\nA cópia em " + j->dstDir +
                        " ficou pronta; o original não foi apagado por completo.";
            if (j->failed > 1)
            {
                StrFormat(b, sizeof(b), "\n%d itens do original não puderam ser apagados.",
                          j->failed);
                text += b;
            }
        }
        // destino pronto (mesmo se a origem não apagou tudo): limpa o
        // recortado para não mover de novo e criar um " (2)" sem querer
        if (j->moveCopied)
        {
            ClearClipboard();
        }
    }
    else
    {
        g_app.resultDir.clear();
        if (j->success)
        {
            g_app.resultTitle = "Excluído";
            StrFormat(b, sizeof(b), "%s foi excluído (%d %s, %s).",
                      PathName(j->srcPath).c_str(), j->filesDone,
                      j->filesDone == 1 ? "arquivo" : "arquivos",
                      FormatBytes(j->bytesDone).c_str());
            text = b;
            // se o copiado estava dentro do que foi excluído, limpa a área
            if (!g_app.clipPath.empty() && PathIsInside(g_app.clipPath, j->srcPath))
            {
                ClearClipboard();
            }
        }
        else if (j->cancel)
        {
            g_app.resultTitle = "Exclusão cancelada";
            StrFormat(b, sizeof(b), "%d de %d arquivos foram excluídos antes do cancelamento.",
                      j->filesDone, j->filesTotal);
            text = b;
        }
        else
        {
            g_app.resultTitle = "A exclusão falhou";
            text = FileJob_Error(j);
            if (j->failed > 1)
            {
                StrFormat(b, sizeof(b), "\n%d itens não puderam ser excluídos.", j->failed);
                text += b;
            }
        }
    }
    if (!text.empty() && text[text.size() - 1] != '.') text += ".";
    g_app.resultText = text;
    Log_Operation(j->op == FILEOP_COPY ? "copiar"
                  : j->op == FILEOP_MOVE ? "mover" : "excluir",
                  PathName(j->srcPath), j->filesDone, j->bytesDone,
                  j->endMs - j->startMs,
                  j->success ? "ok" : j->cancel ? "cancelado" : "erro");
    Sound_Play(j->success ? SND_DONE : j->cancel ? SND_BACK : SND_ERROR);
    FileJob_Free(j);
    g_app.fileJob = 0;
    g_app.mode = MODE_RESULT;
    ReloadKeepingSelection();
}

// ------------------------------------------------------------------ conteúdo

static void OpenContent(const FileItem& it)
{
    FileItem resolved;
    if (!ResolveSplitItem(it, resolved)) return;
    g_app.contentItem = resolved;
    g_app.contentEntries.clear();
    g_app.contentError.clear();
    g_app.contentLoading = true;
    g_app.contentSel = g_app.contentScroll = 0;
    g_app.contentTotal = 0;
    g_app.contentFiles = 0;
    g_app.listJob = List_Start(it.fullPath, it.arc);
    g_app.mode = MODE_CONTENT;
}

static void CloseContent()
{
    if (g_app.listJob) { List_Free(g_app.listJob); g_app.listJob = 0; }
    g_app.contentLoading = false;
    g_app.mode = MODE_BROWSE;
}

static void FinishListJob()
{
    ListJob* j = g_app.listJob;
    g_app.contentLoading = false;
    if (j->success)
    {
        g_app.contentEntries = j->entries;
        g_app.contentTotal = 0;
        g_app.contentFiles = 0;
        for (size_t i = 0; i < g_app.contentEntries.size(); ++i)
            if (!g_app.contentEntries[i].isDir)
            {
                g_app.contentTotal += g_app.contentEntries[i].size;
                g_app.contentFiles++;
            }
    }
    else
        g_app.contentError = j->error;
    List_Free(j);
    g_app.listJob = 0;
}

static const ArcEntry* ContentSelected()
{
    if (g_app.contentSel < 0 || g_app.contentSel >= (int)g_app.contentEntries.size()) return 0;
    return &g_app.contentEntries[g_app.contentSel];
}

// ------------------------------------------------------------------ renomear

static unsigned RenameThread(void* arg)
{
    (void)arg;
    // O teclado do xsdk converte UTF-8, acentos funcionam.
    char desc[160];
    StrFormat(desc, sizeof(desc), "Nome atual: %s (máx. 42 caracteres, sem acentos)",
              g_app.renameOldName.c_str());
    std::string result;
    g_app.renameOk = Plat::PromptText("Renomear", desc, result, false);
    g_app.renameNewName = result;
    g_app.renameDone = true;
    return 0;
}

static void StartRename(const FileItem& it)
{
    if (IsDriveRoot(it.fullPath))
    {
        ShowMessage("Renomear", "Não é possível renomear a raiz de uma unidade.");
        return;
    }
    g_app.renamePath = it.fullPath;
    g_app.renameOldName = it.name;
    g_app.renameNewName.clear();
    g_app.renameOk = false;
    g_app.renameDone = false;
    g_app.renameThread = Plat::ThreadStart(RenameThread, 0);
    g_app.mode = MODE_BROWSE;
    Toast("Digite o novo nome no teclado" CH_ELLIPSIS, COL_TEXT_DIM);
}

static void FinishRename()
{
    if (g_app.renameThread) { Plat::ThreadJoin(g_app.renameThread); g_app.renameThread = 0; }
    if (!g_app.renameOk) return;                    // cancelou no teclado
    std::string name = g_app.renameNewName;
    // apara espaços das pontas (o teclado facilita esbarrar neles)
    while (!name.empty() && name[0] == ' ') name.erase(0, 1);
    while (!name.empty() && name[name.size() - 1] == ' ') name.erase(name.size() - 1);
    if (name == g_app.renameOldName) return;
    std::string why;
    if (!FatxNameIsValid(name, &why))
    {
        ShowMessage("Nome inválido", why);
        return;
    }
    std::string dest = PathJoin(PathParent(g_app.renamePath), name);
    bool isDir = false;
    if (Plat::Exists(dest, &isDir))
    {
        ShowMessage("Renomear", "Já existe um item chamado " + name + " nesta pasta.");
        return;
    }
    if (!Plat::RenameFile(g_app.renamePath, dest))
    {
        ShowMessage("Renomear", "Não foi possível renomear " + g_app.renameOldName + ".");
        return;
    }
    for (size_t i = 0; i < g_app.clipItems.size(); ++i)
        if (g_app.clipItems[i].fullPath == g_app.renamePath)
        {
            g_app.clipItems[i].fullPath = dest;
            g_app.clipItems[i].name = name;
        }
    if (g_app.clipPath == g_app.renamePath)
    {
        g_app.clipPath = dest;
        if (g_app.clipItems.size() == 1) g_app.clipName = name;
    }
    LoadDir(name);
    Toast("Renomeado para " + name, COL_ACCENT);
}

// ------------------------------------------------------------------ criar
// Nova pasta / novo .txt na pasta atual (pedido do Maycon, 2026-12-24
// 23:12). Só em unidade gravável do Xbox (HD interno/USB): Disco e
// Pasta do app são somente leitura aqui, e na aba Celular continua só
// copiar/enviar. Colisão nunca sobrescreve: avisa e não cria nada.

static void OpenText(const FileItem& it);   // definido abaixo

static bool CanWriteHere()
{
    return g_app.drive >= 0 && g_app.drive <= 3 &&
           g_app.drives[g_app.drive].available && !g_app.listError;
}

static unsigned CreateThread(void* arg)
{
    (void)arg;
    std::string result;
    g_app.createOk = Plat::PromptTextWithDefault(
        g_app.createIsDir ? "Nova pasta" : "Novo arquivo de texto",
        g_app.createIsDir
            ? "Nome da pasta (máx. 42 caracteres, sem acentos)"
            : "Nome do arquivo .txt (máx. 42 caracteres, sem acentos)",
        g_app.createIsDir ? "Nova pasta" : "novo.txt", result);
    g_app.createName = result;
    g_app.createDone = true;
    return 0;
}

static void StartCreate(bool isDir)
{
    if (!CanWriteHere())
    {
        ShowMessage(isDir ? "Nova pasta" : "Novo arquivo de texto",
                    "Aqui não dá para criar: esta unidade é somente leitura. "
                    "Vá para o HD interno ou um USB.");
        return;
    }
    g_app.createDir = g_app.path;
    g_app.createIsDir = isDir;
    g_app.createName.clear();
    g_app.createOk = false;
    g_app.createDone = false;
    g_app.createThread = Plat::ThreadStart(CreateThread, 0);
    g_app.mode = MODE_BROWSE;
    Toast("Digite o nome no teclado" CH_ELLIPSIS, COL_TEXT_DIM);
}

static bool EndsWithTxt(const std::string& name)
{
    if (name.size() < 4) return false;
    std::string ext = name.substr(name.size() - 4);
    for (size_t i = 0; i < ext.size(); ++i)
        ext[i] = (char)tolower((unsigned char)ext[i]);
    return ext == ".txt";
}

static void FinishCreate()
{
    if (g_app.createThread) { Plat::ThreadJoin(g_app.createThread); g_app.createThread = 0; }
    if (!g_app.createOk) return;                    // cancelou no teclado
    std::string name = g_app.createName;
    while (!name.empty() && name[0] == ' ') name.erase(0, 1);
    while (!name.empty() && name[name.size() - 1] == ' ') name.erase(name.size() - 1);
    if (!g_app.createIsDir && !name.empty() && !EndsWithTxt(name))
        name += ".txt";
    std::string title = g_app.createIsDir ? "Nova pasta" : "Novo arquivo de texto";
    std::string why;
    if (!FatxNameIsValid(name, &why))
    {
        ShowMessage("Nome inválido", why);
        return;
    }
    std::string dest = PathJoin(g_app.createDir, name);
    bool existsIsDir = false;
    if (Plat::Exists(dest, &existsIsDir))
    {
        ShowMessage(title, "Já existe um item chamado " + name +
                    " nesta pasta. Nada foi sobrescrito.");
        return;
    }
    bool ok = false;
    if (g_app.createIsDir)
    {
        ok = Plat::CreateDir(dest) && Plat::Exists(dest, &existsIsDir) && existsIsDir;
    }
    else
    {
        void* f = Plat::FileCreate(dest);           // não existia: não trunca nada
        if (f) { Plat::FileClose(f); ok = Plat::Exists(dest, &existsIsDir) && !existsIsDir; }
    }
    if (!ok)
    {
        ShowMessage(title, "Não foi possível criar " + name + " em " +
                    g_app.createDir + ".");
        return;
    }
    if (g_app.path == g_app.createDir)
        LoadDir(name);
    Toast(g_app.createIsDir ? "Pasta " + name + " criada"
                            : "Arquivo " + name + " criado", COL_ACCENT);
    if (!g_app.createIsDir && g_app.path == g_app.createDir)
    {
        const FileItem* it = App_Selected();
        if (it && it->name == name)
        {
            FileItem copy = *it;
            OpenText(copy);                          // já abre no editor
        }
    }
}

// ------------------------------------------------------------------ entrada

static int RepeatAxis(const PadState& pad)
{
    if (pad.buttons & BTN_UP)   return -1;
    if (pad.buttons & BTN_DOWN) return 1;
    if (pad.stickY > 16000)     return -1;
    if (pad.stickY < -16000)    return 1;
    if (pad.buttons & (BTN_LT | BTN_LEFT))  return -100;   // página anterior
    if (pad.buttons & (BTN_RT | BTN_RIGHT)) return 100;    // página seguinte
    return 0;
}

// devolve -1/+1 (ou -100/+100 para páginas) com repetição, 0 se nada
static int Navigation(const PadState& pad)
{
    int dir = RepeatAxis(pad);
    if (dir == 0) { g_app.repeatDir = 0; return 0; }
    if (dir != g_app.repeatDir)
    {
        g_app.repeatDir = dir;
        g_app.repeatAt = g_app.now + 380;
        return dir;
    }
    if ((int)(g_app.now - g_app.repeatAt) >= 0)
    {
        g_app.repeatAt = g_app.now + (dir == 1 || dir == -1 ? 70 : 160);
        return dir;
    }
    return 0;
}

static void ClampSelection()
{
    int n = (int)g_app.items.size();
    if (g_app.sel >= n) g_app.sel = n - 1;
    if (g_app.sel < 0) g_app.sel = 0;
    int vis = Ui_VisibleRows();
    if (g_app.sel < g_app.scroll) g_app.scroll = g_app.sel;
    if (g_app.sel >= g_app.scroll + vis) g_app.scroll = g_app.sel - vis + 1;
    if (g_app.scroll > n - vis) g_app.scroll = n - vis;
    if (g_app.scroll < 0) g_app.scroll = 0;
}

static void RefreshBrowse()
{
    RefreshDrives(true);
    UpdateFreeSpace(g_app.drive);
    LoadDir(App_Selected() ? App_Selected()->name : std::string());
    Toast("Atualizado", COL_TEXT_DIM);
}

static void OpenLaunchDialog(const FileItem& it)
{
    g_app.launchItem = it;
    g_app.launchPath = it.kind == KIND_GOD && !it.god.headerPath.empty()
                           ? it.god.headerPath : it.fullPath;
    OpenDialog(DLG_LAUNCH);
}

static void StartPlayer(const FileItem& it)
{
    if (g_app.player) { Player_Free(g_app.player); g_app.player = 0; }
    g_app.playerItem = it;
    g_app.player = Player_Start(it.fullPath);
    Sound_SetPlayerActive(g_app.player != 0);
    if (!g_app.player)
    {
        ShowMessage("Tocar MP3", "Não foi possível abrir " + it.name + ".");
        return;
    }
    g_app.mode = MODE_PLAYER;
}

// ------------------------------------------------------------------ texto

static void TextRewrap()
{
    g_app.textDisplay = Text_Wrap(g_app.textDoc, Ui_TextWidth());
    int n = (int)g_app.textDoc.lines.size();
    if (g_app.textSel >= n) g_app.textSel = n - 1;
    if (g_app.textSel < 0) g_app.textSel = 0;
}

// mantém a linha selecionada visível (rolagem em linhas de exibição)
static void TextClampScroll()
{
    int vis = Ui_TextRows();
    int total = (int)g_app.textDisplay.size();
    int first = -1, last = -1;
    for (int i = 0; i < total; ++i)
        if (g_app.textDisplay[i].logical == g_app.textSel)
        {
            if (first < 0) first = i;
            last = i;
        }
    if (first < 0) { g_app.textScroll = 0; return; }
    if (first < g_app.textScroll) g_app.textScroll = first;
    if (last >= g_app.textScroll + vis) g_app.textScroll = last - vis + 1;
    if (g_app.textScroll > total - vis) g_app.textScroll = total - vis;
    if (g_app.textScroll < 0) g_app.textScroll = 0;
}

static void OpenText(const FileItem& it)
{
    std::string error;
    if (!Text_Load(it.fullPath, g_app.textDoc, error))
    {
        ShowMessage("Abrir texto", error);
        return;
    }
    g_app.textSel = 0;
    g_app.textScroll = 0;
    g_app.textDirty = false;
    g_app.textExitAfterSave = false;
    TextRewrap();
    g_app.mode = MODE_TEXT;
    if (g_app.textDoc.truncated)
        Toast("Arquivo grande: mostrando os primeiros 8 MB, só leitura", COL_WARN);
}

static unsigned TextEditThread(void* arg)
{
    (void)arg;
    char desc[192];
    if (g_app.textEditInsert)
        StrFormat(desc, sizeof(desc),
                  "Nova linha depois da linha %d (máx. %d caracteres)",
                  g_app.textEditLine + 1, TEXT_MAX_LINE_CHARS);
    else
        StrFormat(desc, sizeof(desc), "Linha %d de %d (máx. %d caracteres)",
                  g_app.textEditLine + 1, (int)g_app.textDoc.lines.size(),
                  TEXT_MAX_LINE_CHARS);
    std::string initial = g_app.textEditInsert
        ? std::string() : g_app.textDoc.lines[g_app.textEditLine];
    std::string result;
    g_app.textEditOk = Plat::PromptTextWithDefault(
        g_app.textEditInsert ? "Nova linha" : "Editar linha", desc,
        initial, result);
    g_app.textEditResult = result;
    g_app.textEditDone = true;
    return 0;
}

static void StartTextEdit(bool insert)
{
    if (g_app.textDoc.truncated)
    {
        ShowTextMessage("Editar texto",
                        "Este arquivo passa de 8 MB e abriu só para leitura, "
                        "para não apagar o resto ao salvar.");
        return;
    }
    if (!insert &&
        Text_LineChars(g_app.textDoc.lines[g_app.textSel]) > TEXT_MAX_LINE_CHARS)
    {
        char b[256];
        StrFormat(b, sizeof(b),
                  "A linha %d tem %d caracteres e o teclado na tela aceita "
                  "no máximo %d por vez, então ela não pode ser editada aqui. "
                  "As outras linhas podem.",
                  g_app.textSel + 1,
                  Text_LineChars(g_app.textDoc.lines[g_app.textSel]),
                  TEXT_MAX_LINE_CHARS);
        ShowTextMessage("Editar linha", b);
        return;
    }
    g_app.textEditLine = g_app.textSel;
    g_app.textEditInsert = insert;
    g_app.textEditOk = false;
    g_app.textEditDone = false;
    g_app.textEditResult.clear();
    g_app.textEditThread = Plat::ThreadStart(TextEditThread, 0);
    Toast("Digite no teclado" CH_ELLIPSIS, COL_TEXT_DIM);
}

static void FinishTextEdit()
{
    if (g_app.textEditThread)
    {
        Plat::ThreadJoin(g_app.textEditThread);
        g_app.textEditThread = 0;
    }
    if (!g_app.textEditOk) return;             // cancelou no teclado
    std::string line = g_app.textEditResult;
    // o teclado é de uma linha só; quebra colada vira espaço
    for (size_t i = 0; i < line.size(); ++i)
        if (line[i] == '\r' || line[i] == '\n') line[i] = ' ';
    if (g_app.textEditInsert)
    {
        g_app.textDoc.lines.insert(
            g_app.textDoc.lines.begin() + g_app.textEditLine + 1, line);
        g_app.textSel = g_app.textEditLine + 1;
        g_app.textDirty = true;
    }
    else if (line != g_app.textDoc.lines[g_app.textEditLine])
    {
        g_app.textDoc.lines[g_app.textEditLine] = line;
        g_app.textDirty = true;
    }
    TextRewrap();
    TextClampScroll();
    if (g_app.textDirty)
        Toast("Alterado. Aperte START para salvar.", COL_ACCENT);
}

static void DoTextSave()
{
    std::string error, backup;
    if (!Text_Save(g_app.textDoc, error, &backup))
    {
        ShowTextMessage("Salvar texto", error);
        return;
    }
    g_app.textDirty = false;
    Sound_Play(SND_DONE);
    Plat::Log("Texto salvo: %s (backup %s)", g_app.textDoc.path.c_str(),
              backup.c_str());
    if (g_app.textExitAfterSave)
    {
        g_app.textExitAfterSave = false;
        g_app.mode = MODE_BROWSE;
        LoadDir(g_app.textDoc.name);
        Toast("Salvo. Backup: " + PathName(backup), COL_ACCENT);
    }
    else
    {
        g_app.mode = MODE_TEXT;
        Toast("Salvo. Backup: " + PathName(backup), COL_ACCENT);
    }
}

static void UpdateText(unsigned pressed, int nav)
{
    if (g_app.textEditThread) return;          // teclado aberto
    int n = (int)g_app.textDoc.lines.size();
    if (nav == 1 || nav == -1)
    {
        g_app.textSel += nav;
        if (g_app.textSel < 0) g_app.textSel = 0;
        if (g_app.textSel >= n) g_app.textSel = n - 1;
        TextClampScroll();
    }
    else if (nav == 100 || nav == -100)
    {
        g_app.textSel += (nav > 0 ? 1 : -1) * (Ui_TextRows() - 1);
        if (g_app.textSel < 0) g_app.textSel = 0;
        if (g_app.textSel >= n) g_app.textSel = n - 1;
        TextClampScroll();
    }
    if (pressed & (BTN_A | BTN_Y)) StartTextEdit(false);
    else if (pressed & BTN_X) StartTextEdit(true);
    else if (pressed & BTN_START)
    {
        if (g_app.textDirty)
        {
            g_app.textExitAfterSave = false;
            OpenDialog(DLG_TEXT_SAVE);
        }
        else Toast("Nada para salvar", COL_TEXT_DIM);
    }
    else if (pressed & BTN_B)
    {
        if (g_app.textDirty) OpenDialog(DLG_TEXT_EXIT);
        else
        {
            g_app.mode = MODE_BROWSE;
            LoadDir(g_app.textDoc.name);
        }
    }
}

static void OpenSelected()
{
    const FileItem* it = App_Selected();
    if (!it) return;
    if (OnCelular())
    {
        if (it->isDir)
        {
            std::string caminho = g_app.celStackPath.back();
            caminho = caminho.empty() ? it->name : caminho + "/" + it->name;
            g_app.celStackHandle.push_back(it->celHandle);
            g_app.celStackPath.push_back(caminho);
            ClearMarked();
            Celular_Listar(it->celHandle, caminho);
            g_app.items.clear();
            g_app.sel = g_app.scroll = 0;
            g_app.path = CelDisplayPath();
        }
        else
        {
            g_app.celItem = *it;
            OpenDialog(DLG_CEL_COPY);
        }
        return;
    }
    if (it->isDir)
    {
        ClearMarked();
        g_app.path = it->fullPath;
        LoadDir();
    }
    else if (it->kind == KIND_XEX || it->kind == KIND_GOD)
        OpenLaunchDialog(*it);            // A executa (pedindo confirmação)
    else if (it->kind == KIND_MP3)
        StartPlayer(*it);                 // A toca a música
    else if (it->kind == KIND_TEXT)
        OpenText(*it);                    // A abre o texto
    else if (it->arc != ARC_NONE)
        OpenContent(*it);                 // A num compactado vê o conteúdo
    else
        Toast("Não é um compactado " CH_DASH " o MKZip abre ZIP, 7z, RAR, TAR e GZ, executa .xex e jogo GOD, toca MP3 e abre texto (.txt). Aperte Y para opções.", COL_TEXT_DIM);
}

static void DoContextAction(CtxAction action)
{
    const FileItem* it = App_Selected();
    switch (action)
    {
    case CTX_EXECUTE:
        if (it) OpenLaunchDialog(*it);
        break;
    case CTX_PLAY:
        if (it) StartPlayer(*it);
        break;
    case CTX_OPEN_TEXT:
        if (it) OpenText(*it);
        break;
    case CTX_OPEN:
        OpenSelected();
        break;
    case CTX_VIEW:
        if (it) OpenContent(*it);
        break;
    case CTX_EXTRACT:
        if (it) OpenExtractDialog(*it, std::string(), false, false);
        break;
    case CTX_EXTRACT_HERE:
        if (it) OpenExtractDialog(*it, std::string(), false, true);
        break;
    case CTX_TEST:
        if (it) StartTest(*it);
        break;
    case CTX_COPY:
    {
        std::vector<FileItem> items = g_app.marked;
        if (items.empty() && it) items.push_back(*it);
        if (!items.empty())
        {
            SetClipboard(items, false);
            ClearMarked();
            g_app.mode = MODE_BROWSE;
            Toast(g_app.clipName + (items.size() == 1 ? " copiado" : " copiados") +
                  ". Vá à pasta de destino e aperte Y " CH_ARROW " Colar aqui.",
                  COL_ACCENT);
        }
        break;
    }
    case CTX_CUT:
    {
        std::vector<FileItem> items = g_app.marked;
        if (items.empty() && it) items.push_back(*it);
        bool root = false;
        for (size_t i = 0; i < items.size(); ++i)
            if (IsDriveRoot(items[i].fullPath)) root = true;
        if (!items.empty())
        {
            if (root)
                ShowMessage("Recortar", "Não é possível mover a raiz de uma unidade.");
            else if (!CanWriteHere())
                ShowMessage("Recortar",
                            "Aqui não dá para recortar: " + g_app.path +
                            " é somente leitura. Recorte de uma pasta do HD interno ou de um USB.");
            else
            {
                SetClipboard(items, true);
                ClearMarked();
                g_app.mode = MODE_BROWSE;
                Toast(g_app.clipName + (items.size() == 1 ? " recortado" : " recortados") +
                      ". Vá à pasta de destino e aperte Y " CH_ARROW " Colar aqui para mover.",
                      COL_ACCENT);
            }
        }
        break;
    }
    case CTX_PASTE:
        if (!g_app.clipItems.empty())
        {
            std::string missing, inside, sameFolder;
            bool crossDrive = false;
            for (size_t i = 0; i < g_app.clipItems.size(); ++i)
            {
                const FileItem& ci = g_app.clipItems[i];
                bool isDir = false;
                if (!Plat::Exists(ci.fullPath, &isDir)) missing = ci.name;
                else if (ci.isDir && PathIsInside(g_app.path, ci.fullPath))
                    inside = ci.name;
                else if (g_app.clipCut &&
                         PathIsInside(PathParent(ci.fullPath), g_app.path) &&
                         PathIsInside(g_app.path, PathParent(ci.fullPath)))
                    sameFolder = ci.name;
                if (!SameDrivePath(ci.fullPath, g_app.path)) crossDrive = true;
            }
            if (!missing.empty())
            {
                ShowMessage("Colar aqui",
                            std::string("O item ") +
                            (g_app.clipCut ? "recortado (" : "copiado (") +
                            missing + ") não existe mais.");
                ClearClipboard();
            }
            else if (!inside.empty())
                ShowMessage("Colar aqui",
                            inside + (g_app.clipCut
                                ? ": não dá para mover uma pasta para dentro dela mesma."
                                : ": não dá para colar uma pasta dentro dela mesma."));
            else if (g_app.clipCut && !CanWriteHere())
                ShowMessage("Colar aqui",
                            "Aqui não dá para mover: " + g_app.path +
                            " é somente leitura. Vá para uma pasta do HD interno ou de um USB.");
            else if (g_app.clipCut && !sameFolder.empty() &&
                     g_app.clipItems.size() == 1)
                ShowMessage("Colar aqui",
                            sameFolder + " já está nesta pasta (" + g_app.path + ").");
            else if (g_app.clipCut && crossDrive)
                // outra unidade: confirma, porque a origem é apagada
                // depois da cópia conferida
                OpenDialog(DLG_MOVE);
            else
                StartBatch(g_app.clipCut ? 2 : 1, g_app.clipItems,
                           g_app.path, 0, g_app.path);
        }
        break;
    case CTX_RENAME:
        if (it) StartRename(*it);
        break;
    case CTX_DELETE:
    {
        bool root = it && IsDriveRoot(it->fullPath);
        for (size_t i = 0; i < g_app.marked.size(); ++i)
            if (IsDriveRoot(g_app.marked[i].fullPath)) root = true;
        if (root)
            ShowMessage("Excluir", "Não é possível excluir a raiz de uma unidade.");
        else if (it || !g_app.marked.empty())
            OpenDialog(DLG_DELETE);
        break;
    }
    case CTX_NEW_FOLDER:
        StartCreate(true);
        break;
    case CTX_NEW_TEXT:
        StartCreate(false);
        break;
    case CTX_REFRESH:
        g_app.mode = MODE_BROWSE;
        if (OnCelular())
        {
            Celular_Poll();
            if (Celular_Ready())
                Celular_Listar(g_app.celStackHandle.back(), g_app.celStackPath.back());
            LoadCelularItems();
        }
        else RefreshBrowse();
        break;
    case CTX_CEL_COPY:
        if (!g_app.marked.empty())
        {
            g_app.celBatchItems = g_app.marked;
            g_app.celItem = g_app.marked[0];
            OpenDialog(DLG_CEL_COPY);
        }
        else if (it && !it->isDir)
        {
            g_app.celBatchItems.clear();
            g_app.celItem = *it;
            OpenDialog(DLG_CEL_COPY);
        }
        break;
    case CTX_CEL_SEND:
        if (!g_app.marked.empty())
        {
            g_app.celBatchItems.clear();
            g_app.celBatchSkipped = 0;
            for (size_t i = 0; i < g_app.marked.size(); ++i)
            {
                const FileItem& mi = g_app.marked[i];
                if (mi.isDir || mi.size > 0xFFFFFFFFull) g_app.celBatchSkipped++;
                else g_app.celBatchItems.push_back(mi);
            }
            if (g_app.celBatchItems.empty())
                ShowMessage("Enviar para o celular",
                            "Nenhum item marcado pode ir: pasta não envia inteira e arquivo maior que 4 GB vai em partes .001, .002... uma a uma.");
            else
            {
                g_app.celSendSrc = g_app.celBatchItems[0].fullPath;
                g_app.celSendName = ItemsLabel((int)g_app.celBatchItems.size());
                u64 total = 0;
                for (size_t i = 0; i < g_app.celBatchItems.size(); ++i)
                    total += g_app.celBatchItems[i].size;
                g_app.celSendSize = total;
                OpenDialog(DLG_CEL_SEND);
            }
        }
        else if (it && !it->isDir)
        {
            if (it->size > 0xFFFFFFFFull)
                ShowMessage("Enviar para o celular",
                            "Este arquivo passa de 4 GB e o celular não aceita um envio único desse tamanho. Envie as partes .001, .002... uma a uma.");
            else
            {
                g_app.celBatchItems.clear();
                g_app.celBatchSkipped = 0;
                g_app.celSendSrc = it->fullPath;
                g_app.celSendName = it->name;
                g_app.celSendSize = it->size;
                OpenDialog(DLG_CEL_SEND);
            }
        }
        break;
    case CTX_CEL_HERE:
        if (g_app.celPendingCopy && !OnCelular())
            StartCelCopy(g_app.path);
        else if (g_app.celPendingSend && OnCelular())
            StartCelSend(g_app.celStackHandle.back(),
                         g_app.celStackPath.back().empty()
                             ? std::string("raiz do celular")
                             : g_app.celStackPath.back());
        break;
    default:
        g_app.mode = MODE_BROWSE;
        break;
    }
}

static void UpdateBrowse(unsigned pressed, int nav)
{
    if (nav)
    {
        int n = (int)g_app.items.size();
        if (n > 0)
        {
            if (nav == 1 || nav == -1)
                g_app.sel = (g_app.sel + nav + n) % n;              // volta ao início/fim
            else
                g_app.sel += (nav > 0 ? 1 : -1) * (Ui_VisibleRows() - 1);
            ClampSelection();
        }
    }

    const FileItem* it = App_Selected();
    if (pressed & BTN_A)
        OpenSelected();
    else if ((pressed & BTN_X) && it)
    {
        // X marca/desmarca (1 por 1). Extrair aqui continua no menu Y;
        // na tela de conteúdo e nos diálogos o X segue como antes.
        if (OnCelular() && it->isDir)
            Toast("Pasta do celular não copia inteira: entre nela e marque os arquivos com X", COL_TEXT_DIM);
        else
            ToggleMarked(*it);
    }
    else if (pressed & BTN_Y)
    {
        g_app.ctxItems = BuildContextMenu(it != 0, it && it->isDir,
                                          it ? it->arc : ARC_NONE,
                                          !g_app.clipPath.empty(),
                                          it ? it->kind : KIND_OTHER,
                                          OnCelular(), Celular_Ready(),
                                          OnCelular() ? g_app.celPendingSend
                                                      : g_app.celPendingCopy,
                                          CanWriteHere(),
                                          (int)g_app.marked.size());
        g_app.ctxSel = 0;
        g_app.mode = MODE_FILEMENU;
    }
    else if (pressed & BTN_B)
    {
        if (!g_app.marked.empty())
            ClearMarked();              // B limpa a seleção antes de voltar
        else if (OnCelular())
        {
            if (g_app.celStackHandle.size() > 1)
            {
                std::string child = PathName(CelDisplayPath());
                g_app.celStackHandle.pop_back();
                g_app.celStackPath.pop_back();
                ClearMarked();
                Celular_Listar(g_app.celStackHandle.back(), g_app.celStackPath.back());
                g_app.items.clear();
                g_app.sel = g_app.scroll = 0;
                g_app.path = CelDisplayPath();
                (void)child;
            }
            else
                Toast("Você já está na raiz do celular", COL_TEXT_DIM);
        }
        else if (AtDriveRoot())
            Toast(std::string("Você já está no topo de ") + g_app.drives[g_app.drive].label, COL_TEXT_DIM);
        else
        {
            ClearMarked();
            std::string child = PathName(g_app.path);
            g_app.path = PathParent(g_app.path);
            LoadDir(child);
        }
    }
    else if (pressed & BTN_LB) CycleDrive(-1);
    else if (pressed & BTN_RB) CycleDrive(1);
    else if (pressed & BTN_START) { g_app.mode = MODE_MENU; g_app.menuSel = 0; }
    else if (pressed & BTN_BACK) OpenDialog(DLG_EXIT);
}

static void UpdateFileMenu(unsigned pressed, int nav)
{
    int n = (int)g_app.ctxItems.size();
    if (n > 0 && (nav == 1 || nav == -1))
        g_app.ctxSel = (g_app.ctxSel + nav + n) % n;
    if (pressed & (BTN_B | BTN_Y)) { g_app.mode = MODE_BROWSE; return; }
    if ((pressed & BTN_A) && n > 0)
        DoContextAction(g_app.ctxItems[g_app.ctxSel].action);
}

static void ClampContent()
{
    int n = (int)g_app.contentEntries.size();
    if (g_app.contentSel >= n) g_app.contentSel = n - 1;
    if (g_app.contentSel < 0) g_app.contentSel = 0;
    int vis = Ui_ContentRows();
    if (g_app.contentSel < g_app.contentScroll) g_app.contentScroll = g_app.contentSel;
    if (g_app.contentSel >= g_app.contentScroll + vis)
        g_app.contentScroll = g_app.contentSel - vis + 1;
    if (g_app.contentScroll > n - vis) g_app.contentScroll = n - vis;
    if (g_app.contentScroll < 0) g_app.contentScroll = 0;
}

static void OpenContentMenu()
{
    const ArcEntry* e = ContentSelected();
    g_app.ctxItems.clear();
    if (e)
    {
        CtxItem one; one.action = CTX_EXTRACT_ONE;
        one.label = e->isDir ? "Extrair esta pasta" : "Extrair este arquivo";
        g_app.ctxItems.push_back(one);
    }
    CtxItem all; all.action = CTX_EXTRACT_ALL; all.label = "Extrair tudo";
    g_app.ctxItems.push_back(all);
    g_app.ctxSel = 0;
    g_app.mode = MODE_CONTENTMENU;
}

static void UpdateContent(unsigned pressed, int nav)
{
    if (nav && !g_app.contentEntries.empty())
    {
        int n = (int)g_app.contentEntries.size();
        if (nav == 1 || nav == -1)
            g_app.contentSel = (g_app.contentSel + nav + n) % n;
        else
            g_app.contentSel += (nav > 0 ? 1 : -1) * (Ui_ContentRows() - 1);
        ClampContent();
    }
    if (pressed & BTN_B)
        CloseContent();
    else if (!g_app.contentLoading && g_app.contentError.empty() &&
             (pressed & (BTN_A | BTN_Y)))
        OpenContentMenu();
    else if (!g_app.contentLoading && (pressed & BTN_X))
        OpenExtractDialog(g_app.contentItem, std::string(), true, true);
}

static void UpdateContentMenu(unsigned pressed, int nav)
{
    int n = (int)g_app.ctxItems.size();
    if (n > 0 && (nav == 1 || nav == -1))
        g_app.ctxSel = (g_app.ctxSel + nav + n) % n;
    if (pressed & (BTN_B | BTN_Y)) { g_app.mode = MODE_CONTENT; return; }
    if (!((pressed & BTN_A) && n > 0)) return;
    CtxAction action = g_app.ctxItems[g_app.ctxSel].action;
    if (action == CTX_EXTRACT_ONE)
    {
        const ArcEntry* e = ContentSelected();
        if (e) OpenExtractDialog(g_app.contentItem, e->name, true, false);
    }
    else if (action == CTX_EXTRACT_ALL)
        OpenExtractDialog(g_app.contentItem, std::string(), true, false);
}

static bool AnyJobWaiting()
{
    return (g_app.job && g_app.job->waitingForInput) ||
           (g_app.listJob && g_app.listJob->waitingForInput);
}

static void UpdateDialog(unsigned pressed, int nav)
{
    switch (g_app.dialog)
    {
    case DLG_EXTRACT:
        if (nav == 1 || nav == -1 || nav == 100 || nav == -100) g_app.dialogSel ^= 1;
        if (pressed & BTN_X) { g_app.dialogSel = 1; StartExtraction(g_app.path); }
        else if (pressed & BTN_A)
            StartExtraction(g_app.dialogSel == 1 ? g_app.path : g_app.extractTarget);
        else if (pressed & (BTN_B | BTN_BACK))
        {
            g_app.dialog = DLG_NONE;
            g_app.mode = g_app.extractFromContent ? MODE_CONTENT : MODE_BROWSE;
        }
        break;
    case DLG_DELETE:
    {
        const FileItem* it = App_Selected();
        if ((pressed & BTN_A) && (it || !g_app.marked.empty()))
        {
            std::vector<FileItem> items = g_app.marked;
            if (items.empty() && it) items.push_back(*it);
            StartBatch(3, items, std::string(), 0, std::string());
        }
        else if (pressed & BTN_B)
        {
            g_app.dialog = DLG_NONE;
            g_app.mode = MODE_BROWSE;
        }
        break;
    }
    case DLG_MOVE:
        // Mover para outra unidade: copia, confere e só então apaga a
        // origem. A confirmação deixa isso claro antes de começar.
        if ((pressed & BTN_A) && !g_app.clipItems.empty())
            StartBatch(2, g_app.clipItems, g_app.path, 0, g_app.path);
        else if (pressed & BTN_B)
        {
            g_app.dialog = DLG_NONE;
            g_app.mode = MODE_BROWSE;
        }
        break;
    case DLG_LAUNCH:
        if (pressed & BTN_A)
        {
            std::string error;
            Plat::Log("Executando %s", g_app.launchPath.c_str());
            if (!Plat::LaunchTitle(g_app.launchPath, &error))
            {
                g_app.dialog = DLG_NONE;
                ShowMessage("Executar",
                            error.empty() ? "Não foi possível executar este item." : error);
            }
            else
            {
                // No Xbox, LaunchTitle não volta (o outro título assume).
                // No teste do PC ele só registra; volta para a lista.
                g_app.dialog = DLG_NONE;
                g_app.mode = MODE_BROWSE;
                Toast("Executando " + g_app.launchItem.name + CH_ELLIPSIS, COL_ACCENT);
            }
        }
        else if (pressed & BTN_B)
        {
            g_app.dialog = DLG_NONE;
            g_app.mode = MODE_BROWSE;
        }
        break;
    case DLG_EXIT:
        if (pressed & (BTN_A | BTN_BACK)) g_app.exitRequested = true;
        else if (pressed & BTN_B) g_app.mode = MODE_BROWSE;
        break;
    case DLG_CANCEL:
        if ((g_app.job && g_app.job->finished) || (g_app.fileJob && g_app.fileJob->finished))
        { g_app.dialog = DLG_NONE; g_app.mode = MODE_PROGRESS; break; }
        if (pressed & BTN_A)
        {
            if (g_app.batchKind) g_app.batchCancelled = true;
            if (g_app.job) g_app.job->cancel = true;
            if (g_app.fileJob) g_app.fileJob->cancel = true;
            if (g_app.celOpActive)
            {
                g_app.celOpCancel = true;
                Celular_Cancelar();
            }
            g_app.mode = MODE_PROGRESS;
            g_app.dialog = DLG_NONE;
        }
        else if (pressed & BTN_B) { g_app.mode = MODE_PROGRESS; g_app.dialog = DLG_NONE; }
        break;
    case DLG_CEL_COPY:
        if (nav == 1 || nav == -1 || nav == 100 || nav == -100) g_app.dialogSel ^= 1;
        if (pressed & BTN_A)
        {
            if (g_app.dialogSel == 0)
                StartCelCopy(App_CelCopyDest());
            else
            {
                // escolher outra pasta: volta à aba do Xbox e conclui com Y
                g_app.celPendingCopy = true;
                g_app.dialog = DLG_NONE;
                SelectDrive(g_app.xboxDrive);
                if (!g_app.xboxPath.empty()) { g_app.path = g_app.xboxPath; LoadDir(); }
                g_app.mode = MODE_BROWSE;
                Toast("Escolha a pasta e aperte Y " CH_ARROW " Copiar do celular para aqui", COL_ACCENT);
            }
        }
        else if (pressed & (BTN_B | BTN_BACK))
        {
            g_app.dialog = DLG_NONE;
            g_app.mode = MODE_BROWSE;
        }
        break;
    case DLG_CEL_SEND:
        if (nav == 1 || nav == -1 || nav == 100 || nav == -100) g_app.dialogSel ^= 1;
        if (pressed & BTN_A)
        {
            if (g_app.dialogSel == 0)
            {
                u32 handle = g_app.celStackHandle.empty() ? 0xFFFFFFFFu
                                                          : g_app.celStackHandle.back();
                std::string pasta = g_app.celStackPath.empty() ||
                                    g_app.celStackPath.back().empty()
                                        ? std::string("raiz do celular")
                                        : g_app.celStackPath.back();
                StartCelSend(handle, pasta);
            }
            else
            {
                g_app.celPendingSend = true;
                g_app.dialog = DLG_NONE;
                SelectDrive(DRIVE_CELULAR);
                g_app.mode = MODE_BROWSE;
                Toast("Escolha a pasta e aperte Y " CH_ARROW " Enviar para esta pasta", COL_ACCENT);
            }
        }
        else if (pressed & (BTN_B | BTN_BACK))
        {
            g_app.dialog = DLG_NONE;
            g_app.mode = MODE_BROWSE;
        }
        break;
    case DLG_TEXT_SAVE:
        if (pressed & BTN_A)
        {
            g_app.dialog = DLG_NONE;
            DoTextSave();
        }
        else if (pressed & BTN_B)
        {
            g_app.dialog = DLG_NONE;
            g_app.textExitAfterSave = false;
            g_app.mode = MODE_TEXT;
        }
        break;
    case DLG_TEXT_EXIT:
        if (pressed & BTN_A)
        {
            g_app.dialog = DLG_NONE;
            g_app.textExitAfterSave = true;
            DoTextSave();
        }
        else if (pressed & BTN_X)
        {
            g_app.dialog = DLG_NONE;
            g_app.textDirty = false;
            g_app.mode = MODE_BROWSE;
            LoadDir(g_app.textDoc.name);
            Toast("Alterações descartadas", COL_TEXT_DIM);
        }
        else if (pressed & BTN_B)
        {
            g_app.dialog = DLG_NONE;
            g_app.mode = MODE_TEXT;
        }
        break;
    case DLG_MESSAGE:
        if (pressed & (BTN_A | BTN_B))
        {
            g_app.dialog = DLG_NONE;
            g_app.mode = g_app.messageReturn;
        }
        break;
    default:
        g_app.mode = MODE_BROWSE;
    }
}

static void UpdateMenu(unsigned pressed, int nav)
{
    if (nav == 1 || nav == -1) g_app.menuSel = (g_app.menuSel + nav + kMenuCount) % kMenuCount;
    if (pressed & (BTN_B | BTN_START)) { g_app.mode = MODE_BROWSE; return; }
    if (!(pressed & BTN_A)) return;
    switch (g_app.menuSel)
    {
    case 0:
        // Remonta as unidades e relê o que está conectado (HD, USBs,
        // disco), atualiza o espaço livre e recarrega a lista atual.
        Plat::MountDrives();
        RefreshDrives(true);
        UpdateFreeSpace(g_app.drive);
        if (OnCelular()) LoadCelularItems();
        else LoadDir(App_Selected() ? App_Selected()->name : std::string());
        g_app.mode = MODE_BROWSE;
        Toast("Unidades procuradas de novo", COL_TEXT_DIM);
        break;
    case 1:
        Sound_SetEnabled(!Sound_Enabled());
        Toast(Sound_Enabled() ? "Sons da interface ligados" : "Sons da interface desligados",
              COL_TEXT_DIM);
        break;
    case 2: g_app.mode = MODE_ABOUT; break;
    case 3: g_app.mode = MODE_BROWSE; OpenDialog(DLG_EXIT); break;
    }
}

// ------------------------------------------------------------------ público

const char* App_MenuItem(int i)
{
    if (i == 1) return Sound_Enabled() ? "Sons da interface: ligados"
                                       : "Sons da interface: desligados";
    return (i >= 0 && i < kMenuCount) ? kMenuItems[i] : "";
}
int         App_MenuCount() { return kMenuCount; }

void App_Init()
{
    static const char* roots[]  = { "Hdd:\\", "Usb0:\\", "Usb1:\\", "Usb2:\\", "Game:\\", "Dvd:\\", "Celular:\\" };
    static const char* labels[] = { "HD interno", "USB 1", "USB 2", "USB 3", "Pasta do app", "Disco", "Celular" };
    g_app.numDrives = 7;
    for (int d = 0; d < 7; ++d)
    {
        g_app.drives[d].root = roots[d];
        g_app.drives[d].label = labels[d];
        g_app.drives[d].available = false;
        g_app.drives[d].freeBytes = g_app.drives[d].totalBytes = 0;
    }
    g_app.mode = MODE_BROWSE;
    g_app.dialog = DLG_NONE;
    g_app.job = 0;
    g_app.fileJob = 0;
    g_app.player = 0;
    g_app.listJob = 0;
    g_app.renameThread = 0;
    g_app.renameDone = false;
    g_app.createThread = 0;
    g_app.createDone = false;
    g_app.textEditThread = 0;
    g_app.textEditDone = false;
    g_app.textDirty = false;
    g_app.textSel = g_app.textScroll = 0;
    g_app.messageReturn = MODE_BROWSE;
    g_app.clipIsDir = false;
    g_app.clipCut = false;
    g_app.marked.clear();
    g_app.clipItems.clear();
    g_app.batchKind = 0;
    g_app.batchIndex = 0;
    g_app.batchDestHandle = 0;
    g_app.batchStartMs = 0;
    g_app.batchBytesDone = 0;
    g_app.batchFilesDone = 0;
    g_app.batchOk = g_app.batchFailed = 0;
    g_app.batchRenamed = g_app.batchCancelled = false;
    g_app.celBatchSkipped = 0;
    g_app.resultDurationMs = 0;
    g_app.contentLoading = false;
    g_app.sel = g_app.scroll = 0;
    g_app.menuSel = 0;
    g_app.ctxSel = 0;
    g_app.prevButtons = 0xFFFFFFFF;           // ignora botões apertados ao abrir
    g_app.repeatDir = 0;
    g_app.now = Plat::TickMs();
    g_app.toastTime = 0;
    g_app.exitRequested = false;
    g_app.drive = 0;
    g_app.xboxDrive = 0;
    g_app.xboxPath = "Hdd:\\";
    g_app.celPendingCopy = g_app.celPendingSend = false;
    g_app.celOpActive = g_app.celOpSend = g_app.celOpCancel = false;
    g_app.celSendSize = 0;
    g_app.celOpSeq = 0;
    g_app.celLastPoll = 0;
    g_app.celStackHandle.clear();
    g_app.celStackPath.clear();
    g_app.resultReturn = MODE_BROWSE;
    Log_Init();
    Sound_Init();
    Celular_Init(Plat::TickMs());
    Celular_Poll();

    Plat::MountDrives();
    RefreshDrives(false);
    g_app.lastDriveCheck = g_app.now;
    for (int d = 0; d < g_app.numDrives; ++d)
        if (g_app.drives[d].available) { SelectDrive(d); return; }
    g_app.path = g_app.drives[0].root;
}

void App_Update(const PadState& pad, unsigned nowMs)
{
    g_app.now = nowMs;
    unsigned buttons = pad.connected ? pad.buttons : 0;
    unsigned pressed = buttons & ~g_app.prevButtons;
    g_app.prevButtons = buttons;
    int nav = Navigation(pad);
    if (g_app.mode != MODE_PLAYER)
    {
        if (nav != 0 || (pressed & (BTN_LB | BTN_RB))) Sound_Play(SND_NAV);
        else if (pressed & BTN_A) Sound_Play(SND_CONFIRM);
        else if (pressed & (BTN_B | BTN_BACK)) Sound_Play(SND_BACK);
    }

    // trabalhos terminados?
    if (g_app.job && g_app.job->finished && g_app.mode == MODE_PROGRESS)
        FinishExtractJob();
    if (g_app.fileJob && g_app.fileJob->finished && g_app.mode == MODE_PROGRESS)
        FinishFileJob();
    if (g_app.listJob && g_app.listJob->finished && g_app.mode == MODE_CONTENT)
        FinishListJob();
    if (g_app.renameThread && g_app.renameDone)
        FinishRename();
    if (g_app.createThread && g_app.createDone)
        FinishCreate();
    if (g_app.textEditThread && g_app.textEditDone)
        FinishTextEdit();

    // Estado do celular pelo arquivo de correio: ler é abrir/ler/
    // fechar no mesmo HD onde a extração grava, então não precisa
    // ser a cada 200 ms. Navegando na aba, 500 ms; com cópia/envio
    // andando (progresso na tela), 250 ms.
    unsigned celPollMs = (g_app.celOpActive || g_app.celPendingCopy ||
                          g_app.celPendingSend) ? 250 : 500;
    if ((OnCelular() || g_app.celOpActive || g_app.celPendingCopy ||
         g_app.celPendingSend) && nowMs - g_app.celLastPoll >= celPollMs)
    {
        g_app.celLastPoll = nowMs;
        if (Celular_Poll()) CelularTick();
        else if (g_app.celOpActive && nowMs - g_app.celOpStartMs > 30000 &&
                 Celular_State().pedidoConfirmado < g_app.celOpSeq)
            FinishCelOp(false);
    }

    // conferir unidades conectadas enquanto navega
    if (g_app.mode == MODE_BROWSE && !OnCelular() && nowMs - g_app.lastDriveCheck > 4000)
    {
        g_app.lastDriveCheck = nowMs;
        RefreshDrives(true);
    }

    switch (g_app.mode)
    {
    case MODE_BROWSE:      if (!g_app.renameThread) UpdateBrowse(pressed, nav); break;
    case MODE_FILEMENU:    UpdateFileMenu(pressed, nav); break;
    case MODE_CONTENT:     UpdateContent(pressed, nav); break;
    case MODE_CONTENTMENU: UpdateContentMenu(pressed, nav); break;
    case MODE_DIALOG:      UpdateDialog(pressed, nav); break;
    case MODE_MENU:        UpdateMenu(pressed, nav); break;
    case MODE_PLAYER:
        if (g_app.player)
        {
            if (pressed & BTN_A) Player_TogglePause(g_app.player);
            else if (pressed & BTN_LEFT) Player_SeekSeconds(g_app.player, -10);
            else if (pressed & BTN_RIGHT) Player_SeekSeconds(g_app.player, 10);
            else if (pressed & (BTN_B | BTN_BACK))
            {
                Player_Free(g_app.player);
                g_app.player = 0;
                Sound_SetPlayerActive(false);
                g_app.mode = MODE_BROWSE;
            }
            else if (g_app.player->finished)
            {
                bool failed = g_app.player->failed;
                std::string error = g_app.player->error;
                Player_Free(g_app.player);
                g_app.player = 0;
                Sound_SetPlayerActive(false);
                if (failed)
                    ShowMessage("Tocar MP3",
                                error.empty() ? "Não foi possível tocar este MP3." : error);
                else
                {
                    g_app.mode = MODE_BROWSE;
                    Toast("Fim da música", COL_TEXT_DIM);
                }
            }
        }
        else g_app.mode = MODE_BROWSE;
        break;
    case MODE_TEXT:        UpdateText(pressed, nav); break;
    case MODE_ABOUT:       if (pressed & (BTN_A | BTN_B | BTN_START)) g_app.mode = MODE_BROWSE; break;
    case MODE_PROGRESS:
        if (!AnyJobWaiting() && (pressed & (BTN_B | BTN_BACK)))
        {
            bool running = (g_app.job && !g_app.job->cancel) ||
                           (g_app.fileJob && !g_app.fileJob->cancel) ||
                           (g_app.celOpActive && !g_app.celOpCancel);
            if (running) OpenDialog(DLG_CANCEL);
        }
        break;
    case MODE_RESULT:
        if ((pressed & BTN_A) && !g_app.resultDir.empty())
        {
            bool isDir = false;
            if (Plat::Exists(g_app.resultDir, &isDir) && isDir && g_app.resultDir != g_app.path)
            {
                if (OnCelular()) SelectDrive(g_app.xboxDrive);
                g_app.path = g_app.resultDir;
                LoadDir();
            }
            g_app.mode = MODE_BROWSE;
        }
        else if (pressed & BTN_B)
            g_app.mode = g_app.resultReturn;
        break;
    }
}

void App_Draw(Canvas& c) { Ui_Draw(c, g_app); }

bool App_ExitRequested() { return g_app.exitRequested; }

void App_Shutdown()
{
    if (g_app.job) { Job_Free(g_app.job); g_app.job = 0; }
    if (g_app.fileJob) { FileJob_Free(g_app.fileJob); g_app.fileJob = 0; }
    if (g_app.listJob) { List_Free(g_app.listJob); g_app.listJob = 0; }
    if (g_app.renameThread) { Plat::ThreadJoin(g_app.renameThread); g_app.renameThread = 0; }
    if (g_app.textEditThread) { Plat::ThreadJoin(g_app.textEditThread); g_app.textEditThread = 0; }
    if (g_app.player) { Player_Free(g_app.player); g_app.player = 0; }
    Sound_Shutdown();
}
