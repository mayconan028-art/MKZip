// Ui.cpp - todas as telas, desenhadas no framebuffer 1280x720 por software.
// Painéis escuros, abas de unidade e menu de opções no estilo do Aurora.
#include "App.h"
#include <string.h>
#include <stdlib.h>

static const int M = 40;                         // margem externa
static const int LIST_X = 40, LIST_Y = 140, LIST_W = 780, LIST_H = 470;
static const int ROWS_Y = 196, ROW_H = 44;
static const int DET_X = 840, DET_Y = 140, DET_W = 400, DET_H = 470;
static const int HINT_CY = 668;

int Ui_VisibleRows() { return (LIST_Y + LIST_H - 8 - ROWS_Y) / ROW_H; }

// tela de conteúdo (cartão central)
static const int CT_X = 90, CT_Y = 96, CT_W = 1100, CT_H = 528;
static const int CT_ROWS_Y = CT_Y + 104, CT_ROW_H = 40;
int Ui_ContentRows() { return (CT_Y + CT_H - 64 - CT_ROWS_Y) / CT_ROW_H; }

// tela de texto (mesmo cartão do conteúdo, linhas mais baixas)
static const int TX_ROW_H = 26;
int Ui_TextRows() { return (CT_Y + CT_H - 56 - CT_ROWS_Y) / TX_ROW_H; }
int Ui_TextWidth() { return CT_W - 32 - 72 - 28; }   // margens + nº da linha

static u32* s_bg = 0;                            // fundo em cache

static void DrawBackground(Canvas& c)
{
    if (!s_bg)
    {
        s_bg = (u32*)malloc(SCREEN_W * SCREEN_H * 4);
        Canvas b;
        Gfx_Init(b, s_bg, SCREEN_W, SCREEN_H);
        Gfx_GradientV(b, 0, 0, SCREEN_W, SCREEN_H, COL_BG2, COL_BG);
        // brilho suave atrás do cabeçalho
        for (int r = 0; r < 12; ++r)
            Gfx_Circle(b, 200.0f, -380.0f, 640.0f - r * 30, 0x023DDC84);
        Gfx_Fill(b, 0, 0, SCREEN_W, 3, COL_ACCENT);
    }
    memcpy(c.px, s_bg, SCREEN_W * SCREEN_H * 4);
}

static void DrawLogo(Canvas& c, int x, int y, int s)
{
    Gfx_RoundRect(c, x, y, s, s, s / 4, COL_ACCENT);
    // "MK" bem grosso, centrado na caixinha verde
    const Font& f = (s >= 50) ? g_font_body_b : g_font_small_b;
    int tw = Gfx_TextWidth(f, "MK");
    Gfx_Text(c, f, x + (s - tw) / 2, y + (s - f.lineHeight) / 2 + 1, "MK", 0xFF0D1015);
}

static void DrawHeader(Canvas& c, App& a)
{
    DrawLogo(c, M, 22, 44);
    int x = Gfx_Text(c, g_font_title, M + 58, 24, APP_NAME, COL_TEXT);
    Gfx_Text(c, g_font_small_b, x + 14, 36, "Gerenciador de arquivos para Xbox 360", COL_TEXT_DIM);
    char clock[16];
    Plat::ClockText(clock, sizeof(clock));
    Gfx_TextRight(c, g_font_body_b, SCREEN_W - M, 32, clock, COL_TEXT);

    // abas de unidade
    int cy = 106;
    int tx = Gfx_PillGlyph(c, M, cy, "LB") + 12;
    for (int d = 0; d < a.numDrives; ++d)
    {
        const Drive& dr = a.drives[d];
        const char* label = (d == DRIVE_DISCO && !dr.available) ? "Disco (sem disco)"
                            : (d == DRIVE_CELULAR && Celular_State().valid &&
                               Celular_State().lento) ? "Celular (lento)"
                            : dr.label;
        int tw = Gfx_TextWidth(g_font_small_b, label) + 24;
        bool active = (d == a.drive);
        u32 col = active ? COL_ACCENT : (dr.available ? COL_TEXT_DIM : COL_TEXT_FAINT);
        if (active)
        {
            Gfx_RoundRect(c, tx, cy - 17, tw, 34, 17, 0xFF1C3A2A);
            Gfx_RoundRectOutline(c, tx, cy - 17, tw, 34, 17, 1, 0xFF2C6B47);
        }
        Gfx_Text(c, g_font_small_b, tx + 12, cy - g_font_small_b.lineHeight / 2, label, col);
        if (!dr.available)
            Gfx_Fill(c, tx + 12, cy, tw - 24, 1, 0x607D8896);
        tx += tw + 4;
    }
    Gfx_PillGlyph(c, tx + 6, cy, "RB");
}

static void FileTypeText(const FileItem& it, char* out, int n)
{
    if (it.isDir) { StrFormat(out, n, "Pasta"); return; }
    std::string sz = FormatBytes(it.size);
    if (it.arc != ARC_NONE && it.splitPart > 0)
        StrFormat(out, n, "%s " CH_DOT " parte %d " CH_DOT " %s",
                  ArcTypeLabel(it.arc), it.splitPart, sz.c_str());
    else if (it.arc != ARC_NONE) StrFormat(out, n, "%s " CH_DOT " %s", ArcTypeLabel(it.arc), sz.c_str());
    else if (it.kind != KIND_OTHER) StrFormat(out, n, "%s " CH_DOT " %s", ItemKindLabel(it.kind), sz.c_str());
    else StrFormat(out, n, "%s", sz.c_str());
}

static void DrawItemIcon(Canvas& c, const FileItem& it, int x, int y, int s)
{
    if (it.kind == KIND_GOD && it.isDir) Gfx_IconArchive(c, x, y, s, ItemKindColor(it.kind), "GOD");
    else if (it.isDir) Gfx_IconFolder(c, x, y, s);
    else if (it.arc != ARC_NONE) Gfx_IconArchive(c, x, y, s, ArcTypeColor(it.arc), ArcTypeLabel(it.arc));
    else if (it.kind != KIND_OTHER) Gfx_IconArchive(c, x, y, s, ItemKindColor(it.kind), ItemKindLabel(it.kind));
    else Gfx_IconFile(c, x, y, s);
}

static void DrawList(Canvas& c, App& a)
{
    Gfx_RoundRect(c, LIST_X, LIST_Y, LIST_W, LIST_H, 16, COL_PANEL);

    // cabeçalho com o caminho
    Gfx_IconFolder(c, LIST_X + 18, LIST_Y + 12, 30);
    char count[64];
    if (!a.marked.empty())
        StrFormat(count, sizeof(count), "%d selecionado%s " CH_DOT " %d itens",
                  (int)a.marked.size(), a.marked.size() == 1 ? "" : "s",
                  (int)a.items.size());
    else
        StrFormat(count, sizeof(count), a.items.size() == 1 ? "1 item" : "%d itens", (int)a.items.size());
    int cw = Gfx_TextWidth(g_font_small, count);
    Gfx_TextFit(c, g_font_body_b, LIST_X + 60, LIST_Y + 14, LIST_W - 100 - cw, a.path.c_str(), COL_TEXT, true);
    Gfx_TextRight(c, g_font_small, LIST_X + LIST_W - 22, LIST_Y + 18, count, COL_TEXT_DIM);
    Gfx_Fill(c, LIST_X + 16, LIST_Y + 50, LIST_W - 32, 1, COL_LINE);

    int vis = Ui_VisibleRows();
    int rowsBottom = ROWS_Y + vis * ROW_H;

    if (a.drive == DRIVE_CELULAR &&
        (!Celular_State().valid || Celular_State().fase == CEL_SEM_CELULAR ||
         Celular_State().fase == CEL_CONECTANDO ||
         (Celular_State().fase == CEL_ERRO && a.items.empty())))
    {
        const CelState& st = Celular_State();
        Gfx_IconDrive(c, LIST_X + LIST_W / 2 - 40, ROWS_Y + 70, 80, COL_TEXT_FAINT);
        std::string t = !st.valid ? "Plugin MKUSB não encontrado"
                        : !st.mensagem.empty() ? st.mensagem
                        : st.fase == CEL_CONECTANDO ? "Conectando ao celular" CH_ELLIPSIS
                        : "Plugue o celular no USB";
        Gfx_TextCenter(c, g_font_head, LIST_X + LIST_W / 2, ROWS_Y + 176, t.c_str(),
                       st.fase == CEL_ERRO ? COL_WARN : COL_TEXT);
        Gfx_TextWrap(c, g_font_body, LIST_X + 90, ROWS_Y + 220, LIST_W - 180, 3,
                     !st.valid
                         ? "Confira se o plugin MKUSB está no launch.ini e reinicie o Xbox. Ele acorda 45 segundos depois de ligar."
                         : "No celular, escolha Transferência de arquivos. Se ele trocar de modo USB, o plugin tenta de novo sozinho.",
                     COL_TEXT_DIM, 4);
        return;
    }
    if (!a.drives[a.drive].available)
    {
        Gfx_IconDrive(c, LIST_X + LIST_W / 2 - 40, ROWS_Y + 90, 80, COL_TEXT_FAINT);
        std::string t = std::string(a.drives[a.drive].label) + " não está conectado";
        if (a.drive == DRIVE_DISCO) t = "Sem disco no leitor";
        Gfx_TextCenter(c, g_font_head, LIST_X + LIST_W / 2, ROWS_Y + 190, t.c_str(), COL_TEXT);
        Gfx_TextCenter(c, g_font_body, LIST_X + LIST_W / 2, ROWS_Y + 232,
                       a.drive == DRIVE_DISCO
                           ? "Coloque um disco no Xbox e aperte Y para atualizar, ou use LB / RB."
                           : "Conecte e aperte Y, ou use LB / RB para escolher outra unidade.",
                       COL_TEXT_DIM);
        return;
    }
    if (a.items.empty())
    {
        Gfx_IconFolder(c, LIST_X + LIST_W / 2 - 40, ROWS_Y + 80, 80);
        Gfx_TextCenter(c, g_font_head, LIST_X + LIST_W / 2, ROWS_Y + 186,
                       a.listError ? "Esta pasta não pôde ser aberta" : "Esta pasta está vazia", COL_TEXT);
        char hint[128];
        if (a.listError) StrFormat(hint, sizeof(hint), "Erro %08X " CH_DOT " aperte Y para tentar de novo, B para voltar.", Plat::LastError());
        else if (!a.clipPath.empty()) StrFormat(hint, sizeof(hint), "Aperte Y " CH_ARROW " Colar aqui para %s %s, ou B para voltar.",
                                                a.clipCut ? "mover" : "colar", a.clipName.c_str());
        else StrFormat(hint, sizeof(hint), "Aperte B para voltar.");
        Gfx_TextCenter(c, g_font_body, LIST_X + LIST_W / 2, ROWS_Y + 228, hint, COL_TEXT_DIM);
        return;
    }

    Gfx_SetClip(c, LIST_X, ROWS_Y - 4, LIST_W, rowsBottom - ROWS_Y + 8);
    for (int r = 0; r < vis && a.scroll + r < (int)a.items.size(); ++r)
    {
        int idx = a.scroll + r;
        const FileItem& it = a.items[idx];
        int y = ROWS_Y + r * ROW_H;
        bool selected = (idx == a.sel);
        if (selected)
        {
            Gfx_RoundRect(c, LIST_X + 10, y, LIST_W - 34, ROW_H - 2, 10, COL_SELECT);
            Gfx_RoundRect(c, LIST_X + 10, y + 8, 4, ROW_H - 18, 2, COL_ACCENT);
        }
        else if (r & 1)
            Gfx_RoundRect(c, LIST_X + 10, y, LIST_W - 34, ROW_H - 2, 10, COL_ROW_ALT);

        bool marked = false;
        for (size_t mi = 0; mi < a.marked.size(); ++mi)
            if (a.marked[mi].fullPath == it.fullPath &&
                a.marked[mi].celHandle == it.celHandle) marked = true;
        // caixinha do X: vazia = não marcado, verde com check = marcado
        Gfx_RoundRect(c, LIST_X + 22, y + 10, 22, 22, 6,
                      marked ? COL_ACCENT_DK : 0xFF222831);
        Gfx_RoundRectOutline(c, LIST_X + 22, y + 10, 22, 22, 6, 2,
                             marked ? COL_ACCENT : 0xFF4A5462);
        if (marked)
            Gfx_IconCheck(c, LIST_X + 33, y + 21, 11, COL_ACCENT_DK);
        DrawItemIcon(c, it, LIST_X + 54, y + 6, 30);
        char type[64];
        FileTypeText(it, type, sizeof(type));
        int tw = Gfx_TextWidth(g_font_small, type);
        int right = LIST_X + LIST_W - 40;
        bool cutItem = false;
        if (a.clipCut)
            for (size_t ci = 0; ci < a.clipItems.size(); ++ci)
                if (a.clipItems[ci].fullPath == it.fullPath) cutItem = true;
        Gfx_TextFit(c, selected ? g_font_body_b : g_font_body, LIST_X + 96, y + 8,
                    right - tw - 24 - (LIST_X + 96), it.name.c_str(),
                    cutItem ? COL_TEXT_FAINT : COL_TEXT);
        Gfx_TextRight(c, g_font_small, right, y + 11, type,
                      it.arc != ARC_NONE ? (ArcTypeColor(it.arc) | 0xFF000000)
                      : it.kind != KIND_OTHER ? (ItemKindColor(it.kind) | 0xFF000000)
                      : COL_TEXT_DIM);
    }
    Gfx_ResetClip(c);

    // barra de rolagem
    int n = (int)a.items.size();
    if (n > vis)
    {
        int trackY = ROWS_Y, trackH = rowsBottom - ROWS_Y;
        int thumbH = trackH * vis / n;
        if (thumbH < 30) thumbH = 30;
        int thumbY = trackY + (trackH - thumbH) * a.scroll / (n - vis);
        Gfx_RoundRect(c, LIST_X + LIST_W - 16, trackY, 5, trackH, 2, 0xFF222831);
        Gfx_RoundRect(c, LIST_X + LIST_W - 16, thumbY, 5, thumbH, 2, 0xFF4A5462);
    }
}

static void DrawStorage(Canvas& c, App& a, int x, int y, int w)
{
    const Drive& dr = a.drives[a.drive];
    Gfx_Text(c, g_font_small_b, x, y, dr.label, COL_TEXT_DIM);
    if (dr.totalBytes == 0) return;
    std::string t = FormatBytes(dr.freeBytes) + " livres de " + FormatBytes(dr.totalBytes);
    Gfx_TextRight(c, g_font_small_b, x + w, y, t.c_str(), COL_TEXT);
    double used = 1.0 - (double)dr.freeBytes / (double)dr.totalBytes;
    Gfx_ProgressBar(c, x, y + 28, w, 8, used, 0xFF262D38, used > 0.9 ? COL_WARN : 0xFF5C6B7D);
}

static void DrawDetails(Canvas& c, App& a)
{
    Gfx_RoundRect(c, DET_X, DET_Y, DET_W, DET_H, 16, COL_PANEL);
    int x = DET_X + 24, w = DET_W - 48;
    DrawStorage(c, a, x, DET_Y + DET_H - 62, w);
    if (!a.marked.empty())
    {
        char b[80];
        StrFormat(b, sizeof(b), "%d selecionado%s com X " CH_DOT " Y abre as ações",
                  (int)a.marked.size(), a.marked.size() == 1 ? "" : "s");
        Gfx_TextFit(c, g_font_small_b, x, DET_Y + DET_H - 92, w, b, COL_ACCENT);
    }
    else if (!a.clipPath.empty())
    {
        std::string clip = std::string(a.clipCut ? "Recortado: " : "Copiado: ") +
                           a.clipName;
        Gfx_TextFit(c, g_font_small, x, DET_Y + DET_H - 92, w, clip.c_str(), COL_ACCENT);
    }

    const FileItem* it = App_Selected();
    if (!it || !a.drives[a.drive].available)
    {
        Gfx_Text(c, g_font_body, x, DET_Y + 28, "Nada selecionado", COL_TEXT_FAINT);
        return;
    }
    DrawItemIcon(c, *it, x - 6, DET_Y + 20, 60);
    u32 typeCol = it->arc != ARC_NONE ? (ArcTypeColor(it->arc) | 0xFF000000)
                  : it->kind != KIND_OTHER ? (ItemKindColor(it->kind) | 0xFF000000)
                  : COL_TEXT_DIM;
    Gfx_Text(c, g_font_body_b, x + 66, DET_Y + 26,
             it->kind != KIND_OTHER ? ItemKindDescription(it->kind)
             : it->isDir ? "Pasta" : ArcTypeDescriptionFor(it->arc, it->splitPart).c_str(), typeCol);
    if (!it->isDir)
    {
        std::string sz = it->splitPart > 0
            ? "esta parte: " + FormatBytes(it->size) : FormatBytes(it->size);
        Gfx_Text(c, g_font_small, x + 66, DET_Y + 56, sz.c_str(), COL_TEXT_DIM);
    }

    int y = DET_Y + 100;
    int lines = Gfx_TextWrap(c, g_font_head, x, y, w, 2, it->name.c_str(), COL_TEXT);
    y += lines * (g_font_head.lineHeight + 2) + 14;
    if (it->mtime)
    {
        char date[40];
        Plat::FormatFileTime(it->mtime, date, sizeof(date));
        Gfx_Text(c, g_font_small, x, y + 3, "Modificado", COL_TEXT_FAINT);
        Gfx_Text(c, g_font_body, x + 110, y, date, COL_TEXT_DIM);
    }

    // caixa de ações
    int boxY = DET_Y + DET_H - 216;
    if (a.drive == DRIVE_CELULAR)
    {
        Gfx_RoundRect(c, x - 8, boxY, w + 16, 112, 12, COL_PANEL2);
        const CelState& st = Celular_State();
        std::string info = st.fabricante + " " + st.modelo;
        if (st.lento) info += " (conexão lenta)";
        Gfx_TextFit(c, g_font_small, x + 6, boxY + 12, w - 12, info.c_str(), COL_TEXT_FAINT);
        if (it->isDir)
        {
            Gfx_TextWrap(c, g_font_body, x + 6, boxY + 36, w - 12, 1,
                         "Veja o que há dentro dela.", COL_TEXT_DIM);
            int hx = Gfx_Hint(c, x + 6, boxY + 88, "A", "Abrir pasta", COL_TEXT);
            Gfx_Hint(c, hx - 8, boxY + 88, "Y", "Opções", COL_TEXT);
        }
        else
        {
            Gfx_TextWrap(c, g_font_small, x + 6, boxY + 36, w - 12, 2,
                         it->size > 3758096384ull
                             ? "Maior que 4 GB: copia dividido em partes .001, .002... para a pasta que você escolher."
                             : "Copia para a pasta do Xbox que você escolher, sem apagar nada do celular.",
                         COL_TEXT_DIM);
            int hx = Gfx_Hint(c, x + 6, boxY + 88, "A", "Copiar p/ Xbox", COL_TEXT);
            Gfx_Hint(c, hx - 8, boxY + 88, "Y", "Opções", COL_TEXT);
        }
        return;
    }
    Gfx_RoundRect(c, x - 8, boxY, w + 16, 112, 12, COL_PANEL2);
    if (it->arc != ARC_NONE)
    {
        Gfx_Text(c, g_font_small, x + 6, boxY + 12,
                 it->splitPart > 1 ? "Abre pela parte .001 e extrai para:"
                 : it->splitPart == 1 ? "Dividido em partes: extrai para:"
                 : "Extrai para uma nova pasta:", COL_TEXT_FAINT);
        std::string dest = PathName(App_DestinationFor(*it)) + "\\";
        Gfx_TextFit(c, g_font_body_b, x + 6, boxY + 36, w - 12, dest.c_str(), COL_TEXT);
        int hx = Gfx_Hint(c, x + 6, boxY + 88, "A", "Ver conteúdo", COL_TEXT);
        Gfx_Hint(c, hx - 8, boxY + 88, "Y", "Opções", COL_TEXT);
    }
    else if (it->isDir)
    {
        Gfx_Text(c, g_font_small, x + 6, boxY + 12, "Pasta", COL_TEXT_FAINT);
        Gfx_TextWrap(c, g_font_body, x + 6, boxY + 36, w - 12, 1, "Veja o que há dentro dela.", COL_TEXT_DIM);
        int hx = Gfx_Hint(c, x + 6, boxY + 88, "A", "Abrir pasta", COL_TEXT);
        Gfx_Hint(c, hx - 8, boxY + 88, "Y", "Opções", COL_TEXT);
    }
    else if (it->kind == KIND_XEX || it->kind == KIND_GOD)
    {
        Gfx_Text(c, g_font_small, x + 6, boxY + 12,
                 it->kind == KIND_GOD ? "Jogo GOD" : "Executável", COL_TEXT_FAINT);
        std::string info;
        if (it->kind == KIND_GOD && it->god.valid)
        {
            if (!it->god.title.empty()) info = it->god.title + "\n";
            info += "Title ID " + TitleIdText(it->god.titleId);
            if (it->god.discs > 1)
            {
                char b[64];
                StrFormat(b, sizeof(b), " " CH_DOT " disco %d de %d", it->god.disc, it->god.discs);
                info += b;
            }
        }
        else if (it->kind == KIND_GOD)
            info = "Container GOD (cabeçalho não lido).";
        else
            info = "Programa ou jogo do Xbox 360.";
        Gfx_TextWrap(c, g_font_small, x + 6, boxY + 38, w - 12, 2, info.c_str(), COL_TEXT_DIM);
        int hx = Gfx_Hint(c, x + 6, boxY + 88, "A", it->isDir ? "Abrir pasta" : "Executar", COL_TEXT);
        Gfx_Hint(c, hx - 8, boxY + 88, "Y", "Opções", COL_TEXT);
    }
    else if (it->kind == KIND_TEXT)
    {
        Gfx_Text(c, g_font_small, x + 6, boxY + 12, "Texto", COL_TEXT_FAINT);
        Gfx_TextWrap(c, g_font_small, x + 6, boxY + 38, w - 12, 2,
                     "Abre para ler e editar linha por linha, com backup .bak ao salvar.",
                     COL_TEXT_DIM);
        int hx = Gfx_Hint(c, x + 6, boxY + 88, "A", "Abrir texto", COL_TEXT);
        Gfx_Hint(c, hx - 8, boxY + 88, "Y", "Opções", COL_TEXT);
    }
    else if (it->kind == KIND_MP3)
    {
        Gfx_Text(c, g_font_small, x + 6, boxY + 12, "Música", COL_TEXT_FAINT);
        Gfx_TextWrap(c, g_font_small, x + 6, boxY + 38, w - 12, 2,
                     "Toca aqui dentro do MKZip, com pausa e busca.", COL_TEXT_DIM);
        int hx = Gfx_Hint(c, x + 6, boxY + 88, "A", "Tocar", COL_TEXT);
        Gfx_Hint(c, hx - 8, boxY + 88, "Y", "Opções", COL_TEXT);
    }
    else
    {
        Gfx_Text(c, g_font_small, x + 6, boxY + 12, "Não é um compactado", COL_TEXT_FAINT);
        Gfx_TextWrap(c, g_font_small, x + 6, boxY + 38, w - 12, 2,
                     "O MKZip extrai ZIP, 7z, RAR (incl. várias partes), TAR, TAR.GZ e GZ, executa .xex e jogo GOD, toca MP3 e abre texto (.txt/.log/.ini/.cfg). Aperte Y para copiar, renomear ou excluir.",
                     COL_TEXT_DIM);
    }
}

static void DrawHints(Canvas& c, App& a)
{
    Gfx_Fill(c, M, HINT_CY - 30, SCREEN_W - 2 * M, 1, COL_LINE);
    int x = M;
    const FileItem* it = App_Selected();
    if (a.drive == DRIVE_CELULAR && it && !it->isDir)
        x = Gfx_Hint(c, x, HINT_CY, "A", "Copiar p/ Xbox", COL_TEXT);
    else if (it && it->isDir)              x = Gfx_Hint(c, x, HINT_CY, "A", "Abrir", COL_TEXT);
    else if (it && (it->kind == KIND_XEX || it->kind == KIND_GOD))
        x = Gfx_Hint(c, x, HINT_CY, "A", "Executar", COL_TEXT);
    else if (it && it->kind == KIND_MP3)
        x = Gfx_Hint(c, x, HINT_CY, "A", "Tocar", COL_TEXT);
    else if (it && it->kind == KIND_TEXT)
        x = Gfx_Hint(c, x, HINT_CY, "A", "Abrir texto", COL_TEXT);
    else if (it && it->arc != ARC_NONE)
        x = Gfx_Hint(c, x, HINT_CY, "A", "Ver conteúdo", COL_TEXT);
    if (it && !(a.drive == DRIVE_CELULAR && it->isDir))
        x = Gfx_Hint(c, x, HINT_CY, "X", "Selecionar", COL_TEXT);
    x = Gfx_Hint(c, x, HINT_CY, "B", a.marked.empty() ? "Voltar" : "Limpar seleção", COL_TEXT);
    x = Gfx_Hint(c, x, HINT_CY, "Y", "Opções", COL_TEXT);

    // grupo alinhado à direita
    const char* lab[] = { "Menu", "Sair" };
    const char* btn[] = { "START", "BACK" };
    int wTotal = 0;
    for (int i = 0; i < 2; ++i)
        wTotal += Gfx_TextWidth(g_font_small_b, btn[i]) + 18 + 9 + Gfx_TextWidth(g_font_small_b, lab[i]) + 26;
    int rx = SCREEN_W - M - wTotal + 26;
    for (int i = 0; i < 2; ++i) rx = Gfx_Hint(c, rx, HINT_CY, btn[i], lab[i], COL_TEXT);
}

static void DrawToast(Canvas& c, App& a)
{
    if (a.toast.empty()) return;
    unsigned age = a.now - a.toastTime;
    if (age > 3500) return;
    u32 alpha = age > 3000 ? (3500 - age) * 255 / 500 : 255;
    int tw = Gfx_TextWidth(g_font_body, a.toast.c_str());
    if (tw > SCREEN_W - 160) tw = SCREEN_W - 160;
    int w = tw + 48, h = 46, x = (SCREEN_W - w) / 2, y = LIST_Y + LIST_H - h - 18;
    Gfx_RoundRect(c, x, y, w, h, 23, (alpha * 0xF0 / 255) << 24 | 0x2A313C);
    Gfx_TextFit(c, g_font_body, x + 24, y + 9, tw, a.toast.c_str(), (alpha << 24) | (a.toastColor & 0xFFFFFF));
}

// ---------------------------------------------------------------- modais

static void Dim(Canvas& c) { Gfx_Fill(c, 0, 0, SCREEN_W, SCREEN_H, 0xB8000000); }

static void Card(Canvas& c, int x, int y, int w, int h)
{
    Gfx_RoundRect(c, x + 4, y + 8, w, h, 20, 0x60000000);           // sombra
    Gfx_RoundRect(c, x, y, w, h, 20, 0xFF1A2029);
    Gfx_RoundRectOutline(c, x, y, w, h, 20, 1, 0xFF2C3440);
}

// Menu de opções (Y / conteúdo): painel lateral estilo Aurora, com o nome
// do item no topo e a seleção em verde.
static void DrawContextMenu(Canvas& c, App& a, const std::string& title, const std::string& subtitle)
{
    int n = (int)a.ctxItems.size();
    int w = 420, rowH = 50;
    int h = 108 + n * rowH + 56;
    int x = SCREEN_W - M - w, y = (SCREEN_H - h) / 2;
    Card(c, x, y, w, h);
    Gfx_Fill(c, x + 16, y + 20, 4, 44, COL_ACCENT);
    Gfx_TextFit(c, g_font_head, x + 28, y + 18, w - 52, title.c_str(), COL_TEXT);
    Gfx_TextFit(c, g_font_small, x + 28, y + 56, w - 52, subtitle.c_str(), COL_TEXT_DIM);
    Gfx_Fill(c, x + 24, y + 88, w - 48, 1, COL_LINE);
    for (int i = 0; i < n; ++i)
    {
        int iy = y + 100 + i * rowH;
        bool sel = (i == a.ctxSel);
        if (sel)
        {
            Gfx_RoundRect(c, x + 14, iy, w - 28, rowH - 6, 10, COL_SELECT);
            Gfx_RoundRect(c, x + 14, iy + 9, 4, rowH - 24, 2, COL_ACCENT);
        }
        u32 col = a.ctxItems[i].action == CTX_DELETE ? COL_ERROR : COL_TEXT;
        Gfx_Text(c, sel ? g_font_body_b : g_font_body, x + 36, iy + 8,
                 a.ctxItems[i].label.c_str(), col);
        if (a.ctxItems[i].action == CTX_PASTE)
        {
            std::string sub = std::string(a.clipCut ? "mover " : "") + a.clipName;
            Gfx_TextFit(c, g_font_small, x + 36, iy + 30, w - 72, sub.c_str(), COL_TEXT_FAINT);
        }
    }
    int hx = Gfx_Hint(c, x + 28, y + h - 32, "A", "Escolher", COL_TEXT_DIM);
    Gfx_Hint(c, hx, y + h - 32, "B", "Fechar", COL_TEXT_DIM);
}

static void DrawContent(Canvas& c, App& a)
{
    Card(c, CT_X, CT_Y, CT_W, CT_H);
    DrawItemIcon(c, a.contentItem, CT_X + 26, CT_Y + 20, 52);
    Gfx_TextFit(c, g_font_head, CT_X + 94, CT_Y + 22, CT_W - 130, a.contentItem.name.c_str(), COL_TEXT);
    char info[128];
    if (a.contentLoading)
        StrFormat(info, sizeof(info), "%s " CH_DOT " lendo o conteúdo" CH_ELLIPSIS,
                  ArcTypeDescriptionFor(a.contentItem.arc, a.contentItem.splitPart).c_str());
    else if (!a.contentError.empty())
        StrFormat(info, sizeof(info), "%s", ArcTypeDescriptionFor(a.contentItem.arc, a.contentItem.splitPart).c_str());
    else
        StrFormat(info, sizeof(info), "%s " CH_DOT " %d %s " CH_DOT " %s descompactado",
                  ArcTypeDescriptionFor(a.contentItem.arc, a.contentItem.splitPart).c_str(), a.contentFiles,
                  a.contentFiles == 1 ? "arquivo" : "arquivos",
                  FormatBytes(a.contentTotal).c_str());
    Gfx_Text(c, g_font_small, CT_X + 94, CT_Y + 58, info, COL_TEXT_DIM);
    Gfx_Fill(c, CT_X + 24, CT_Y + 88, CT_W - 48, 1, COL_LINE);

    int vis = Ui_ContentRows();
    if (a.contentLoading)
    {
        Gfx_Spinner(c, CT_X + CT_W / 2, CT_ROWS_Y + 120, 22, a.now,
                    COL_ACCENT);
        Gfx_TextCenter(c, g_font_body, CT_X + CT_W / 2, CT_ROWS_Y + 166,
                       (a.listJob && a.listJob->waitingForInput)
                           ? "Aguardando a senha" CH_ELLIPSIS
                           : "Lendo o conteúdo" CH_ELLIPSIS, COL_TEXT_DIM);
    }
    else if (!a.contentError.empty())
    {
        Gfx_IconCross(c, CT_X + CT_W / 2, CT_ROWS_Y + 110, 30, 0xFF8A2E2A);
        Gfx_TextCenter(c, g_font_head, CT_X + CT_W / 2, CT_ROWS_Y + 160,
                       "Não foi possível ler o conteúdo", COL_TEXT);
        // mensagem centralizada em até 2 linhas
        int tw = Gfx_TextWidth(g_font_body, a.contentError.c_str());
        if (tw > CT_W - 160) tw = CT_W - 160;
        Gfx_TextWrap(c, g_font_body, CT_X + (CT_W - tw) / 2, CT_ROWS_Y + 204,
                     CT_W - 160, 2, a.contentError.c_str(), COL_TEXT_DIM, 4);
    }
    else if (a.contentEntries.empty())
    {
        Gfx_TextCenter(c, g_font_head, CT_X + CT_W / 2, CT_ROWS_Y + 150,
                       "Este compactado está vazio", COL_TEXT);
    }
    else
    {
        Gfx_SetClip(c, CT_X, CT_ROWS_Y - 4, CT_W, vis * CT_ROW_H + 8);
        for (int r = 0; r < vis && a.contentScroll + r < (int)a.contentEntries.size(); ++r)
        {
            int idx = a.contentScroll + r;
            const ArcEntry& e = a.contentEntries[idx];
            int y = CT_ROWS_Y + r * CT_ROW_H;
            bool selected = (idx == a.contentSel);
            if (selected)
            {
                Gfx_RoundRect(c, CT_X + 14, y, CT_W - 44, CT_ROW_H - 2, 10, COL_SELECT);
                Gfx_RoundRect(c, CT_X + 14, y + 8, 4, CT_ROW_H - 18, 2, COL_ACCENT);
            }
            else if (r & 1)
                Gfx_RoundRect(c, CT_X + 14, y, CT_W - 44, CT_ROW_H - 2, 10, COL_ROW_ALT);
            if (e.isDir) Gfx_IconFolder(c, CT_X + 30, y + 5, 28);
            else Gfx_IconFile(c, CT_X + 30, y + 5, 28);
            std::string right = e.isDir ? std::string("Pasta") : FormatBytes(e.size);
            if (e.encrypted) right += " " CH_DOT " senha";
            int tw = Gfx_TextWidth(g_font_small, right.c_str());
            int rightX = CT_X + CT_W - 44;
            Gfx_TextFit(c, selected ? g_font_body_b : g_font_body, CT_X + 70, y + 6,
                        rightX - tw - 24 - (CT_X + 70), e.name.c_str(), COL_TEXT);
            Gfx_TextRight(c, g_font_small, rightX, y + 9, right.c_str(),
                          e.encrypted ? COL_WARN : COL_TEXT_DIM);
        }
        Gfx_ResetClip(c);
        int n = (int)a.contentEntries.size();
        if (n > vis)
        {
            int trackH = vis * CT_ROW_H;
            int thumbH = trackH * vis / n;
            if (thumbH < 30) thumbH = 30;
            int thumbY = CT_ROWS_Y + (trackH - thumbH) * a.contentScroll / (n - vis);
            Gfx_RoundRect(c, CT_X + CT_W - 20, CT_ROWS_Y, 5, trackH, 2, 0xFF222831);
            Gfx_RoundRect(c, CT_X + CT_W - 20, thumbY, 5, thumbH, 2, 0xFF4A5462);
        }
    }

    int hy = CT_Y + CT_H - 34;
    int hx = CT_X + 28;
    if (!a.contentLoading && a.contentError.empty())
    {
        hx = Gfx_Hint(c, hx, hy, "A", "Opções do item", COL_TEXT_DIM);
        hx = Gfx_Hint(c, hx, hy, "X", "Extrair tudo aqui", COL_TEXT_DIM);
    }
    Gfx_Hint(c, hx, hy, "B", "Voltar", COL_TEXT_DIM);
    if (!a.contentEntries.empty())
    {
        char pos[48];
        StrFormat(pos, sizeof(pos), "%d de %d", a.contentSel + 1, (int)a.contentEntries.size());
        Gfx_TextRight(c, g_font_small, CT_X + CT_W - 28, hy - g_font_small.lineHeight / 2,
                      pos, COL_TEXT_FAINT);
    }
}

static void DrawExtractDialog(Canvas& c, App& a)
{
    const FileItem& it = a.extractItem;
    int w = 700, h = 396, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
    Card(c, x, y, w, h);
    Gfx_Text(c, g_font_head, x + 32, y + 26, a.extractOnly.empty() ? "Extrair arquivo" : "Extrair item", COL_TEXT);

    DrawItemIcon(c, it, x + 28, y + 76, 56);
    Gfx_TextFit(c, g_font_body_b, x + 96, y + 78, w - 130,
                a.extractOnly.empty() ? it.name.c_str() : a.extractOnly.c_str(), COL_TEXT);
    char info[160];
    if (a.extractOnly.empty() && it.splitPart > 0)
        // o tamanho da .001 sozinha engana; o conjunto é a soma das partes
        StrFormat(info, sizeof(info), "%s " CH_DOT " lê todas as partes (.001, .002...)",
                  ArcTypeDescriptionFor(it.arc, it.splitPart).c_str());
    else if (a.extractOnly.empty())
        StrFormat(info, sizeof(info), "%s " CH_DOT " %s",
                  ArcTypeDescriptionFor(it.arc, it.splitPart).c_str(),
                  FormatBytes(it.size).c_str());
    else
        StrFormat(info, sizeof(info), "De %s", it.name.c_str());
    Gfx_TextFit(c, g_font_small, x + 96, y + 108, w - 130, info, COL_TEXT_DIM);

    // duas escolhas de destino
    const char* titles[2] = { "Nova pasta", "Aqui" };
    std::string paths[2] = { a.extractTarget + "\\", a.path };
    const char* keys[2] = { "A", "X" };
    for (int i = 0; i < 2; ++i)
    {
        int oy = y + 148 + i * 70;
        bool sel = (a.dialogSel == i);
        Gfx_RoundRect(c, x + 24, oy, w - 48, 60, 12, sel ? COL_SELECT : 0xFF20262F);
        if (sel) Gfx_RoundRectOutline(c, x + 24, oy, w - 48, 60, 12, 2, COL_ACCENT_DK);
        Gfx_ButtonGlyph(c, x + 40, oy + 30, keys[i][0]);
        Gfx_Text(c, g_font_body_b, x + 82, oy + 6, titles[i], COL_TEXT);
        Gfx_TextFit(c, g_font_small, x + 82, oy + 33, w - 140, paths[i].c_str(), COL_TEXT_DIM, true);
    }
    const Drive& dr = a.drives[a.drive];
    if (dr.totalBytes)
    {
        std::string fs = FormatBytes(dr.freeBytes) + " livres em " + dr.label;
        Gfx_Text(c, g_font_small, x + 32, y + h - 50, fs.c_str(), COL_TEXT_FAINT);
    }
    int hx = x + w - 32 - (Gfx_TextWidth(g_font_small, "Cancelar") + 26 + 9);
    Gfx_Hint(c, hx, y + h - 40, "B", "Cancelar", COL_TEXT_DIM);
}

static void DrawSimpleDialog(Canvas& c, const char* title, const std::string& text,
                             const char* aLabel, const char* bLabel, u32 accent,
                             const char* xLabel = 0)
{
    int w = 620, h = 262, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
    Card(c, x, y, w, h);
    Gfx_Fill(c, x + 32, y + 26, 4, 30, accent);
    Gfx_Text(c, g_font_head, x + 48, y + 24, title, COL_TEXT);
    Gfx_TextWrap(c, g_font_body, x + 32, y + 82, w - 64, 4, text.c_str(), COL_TEXT_DIM, 4);
    int hx = x + 32;
    if (aLabel) hx = Gfx_Hint(c, hx, y + h - 40, "A", aLabel, COL_TEXT);
    if (xLabel) hx = Gfx_Hint(c, hx, y + h - 40, "X", xLabel, COL_TEXT);
    if (bLabel) Gfx_Hint(c, hx, y + h - 40, "B", bLabel, COL_TEXT);
}

// Progresso genérico: extrair, copiar ou excluir.
struct ProgressInfo
{
    const char* title;
    std::string subtitle;
    std::string current;
    u64 done, total;
    int filesDone, filesTotal;
    unsigned startMs;
    bool cancel, waiting;
};

static ProgressInfo GetProgress(App& a)
{
    ProgressInfo p;
    p.done = p.total = 0;
    p.filesDone = p.filesTotal = 0;
    p.startMs = a.now;
    p.cancel = p.waiting = false;
    p.title = "";
    if (a.celOpActive)
    {
        const CelState& st = Celular_State();
        p.title = a.celOpCancel ? "Cancelando" CH_ELLIPSIS
                                : a.celOpSend ? "Enviando para o celular"
                                              : "Copiando do celular";
        p.subtitle = a.celOpName + " " CH_ARROW " " + a.celOpDest;
        p.current = st.copiaNome.empty() ? a.celOpName : st.copiaNome;
        p.done = st.copiaFeito;
        p.total = st.copiaTotal;
        p.filesDone = 0;
        p.filesTotal = 1;
        p.startMs = a.celOpStartMs;
        if (a.batchKind == 4 || a.batchKind == 5)
        {
            char b[96];
            StrFormat(b, sizeof(b), "item %d de %d " CH_DOT " %s",
                      (int)a.batchIndex + 1, (int)a.batchItems.size(),
                      a.celOpName.c_str());
            p.subtitle = std::string(b) + " " CH_ARROW " " + a.celOpDest;
            p.done += a.batchBytesDone;
            u64 rest = 0;
            for (size_t i = a.batchIndex; i < a.batchItems.size(); ++i)
                rest += a.batchItems[i].size;
            p.total = a.batchBytesDone + rest;
            p.filesDone = a.batchFilesDone;
            p.filesTotal = (int)a.batchItems.size();
            p.startMs = a.batchStartMs;
        }
        p.cancel = a.celOpCancel;
    }
    else if (a.job)
    {
        ExtractJob* j = a.job;
        p.title = j->cancel ? "Cancelando" CH_ELLIPSIS
                            : (j->testOnly ? "Testando arquivo" : "Extraindo");
        p.subtitle = PathName(j->archivePath);
        p.current = j->waitingForInput ? std::string("Aguardando a senha" CH_ELLIPSIS)
                                       : Job_Current(j);
        if (p.current.empty()) p.current = "Lendo o arquivo" CH_ELLIPSIS;
        p.done = j->bytesDone; p.total = j->bytesTotal;
        p.filesDone = j->filesDone; p.filesTotal = j->filesTotal;
        p.startMs = j->startMs;
        p.cancel = j->cancel;
        p.waiting = j->waitingForInput;
    }
    else if (a.fileJob)
    {
        FileJob* j = a.fileJob;
        bool copy = j->op == FILEOP_COPY;
        bool move = j->op == FILEOP_MOVE;
        p.title = j->cancel ? "Cancelando" CH_ELLIPSIS
                            : (copy ? "Copiando" : move ? "Movendo" : "Excluindo");
        p.subtitle = (copy || move)
                         ? (PathName(j->srcPath) + " " CH_ARROW " " + j->dstDir)
                         : j->srcPath;
        p.current = FileJob_Current(j);
        if (p.current.empty()) p.current = copy ? "Preparando a cópia" CH_ELLIPSIS
                                         : move ? "Preparando o mover" CH_ELLIPSIS
                                                : "Preparando a exclusão" CH_ELLIPSIS;
        p.done = j->bytesDone; p.total = j->bytesTotal;
        p.filesDone = j->filesDone; p.filesTotal = j->filesTotal;
        p.startMs = j->startMs;
        p.cancel = j->cancel;
        if (a.batchKind >= 1 && a.batchKind <= 3)
        {
            char b[96];
            StrFormat(b, sizeof(b), "item %d de %d " CH_DOT " %s",
                      (int)a.batchIndex + 1, (int)a.batchItems.size(),
                      PathName(j->srcPath).c_str());
            p.subtitle = (copy || move)
                             ? std::string(b) + " " CH_ARROW " " + j->dstDir
                             : std::string(b);
            p.done += a.batchBytesDone;
            u64 rest = j->bytesTotal;
            for (size_t i = a.batchIndex + 1; i < a.batchItems.size(); ++i)
                if (!a.batchItems[i].isDir) rest += a.batchItems[i].size;
            p.total = a.batchBytesDone + rest;
            p.filesDone += a.batchFilesDone;
            p.filesTotal += (int)a.batchItems.size() - (int)a.batchIndex - 1;
            if (p.filesTotal < p.filesDone) p.filesTotal = p.filesDone;
            p.startMs = a.batchStartMs;
        }
    }
    return p;
}

static void DrawProgress(Canvas& c, App& a)
{
    ProgressInfo p = GetProgress(a);
    int w = 780, h = 330, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
    Card(c, x, y, w, h);

    Gfx_Spinner(c, x + 50, y + 50, 14, a.now, COL_ACCENT);
    Gfx_Text(c, g_font_head, x + 82, y + 20, p.title, COL_TEXT);
    Gfx_TextFit(c, g_font_body, x + 82, y + 56, w - 120, p.subtitle.c_str(), COL_TEXT_DIM, true);

    double frac = p.total ? (double)p.done / (double)p.total : 0.0;
    if (frac > 1) frac = 1;

    Gfx_Text(c, g_font_small, x + 32, y + 112, "Arquivo atual", COL_TEXT_FAINT);
    Gfx_TextFit(c, g_font_body_b, x + 32, y + 136, w - 64, PathName(p.current).c_str(), COL_TEXT);

    Gfx_ProgressBar(c, x + 32, y + 190, w - 64, 14, frac, 0xFF262D38, COL_ACCENT);
    char pct[16];
    StrFormat(pct, sizeof(pct), "%d%%", (int)(frac * 100));
    Gfx_TextRight(c, g_font_head, x + w - 32, y + 214, pct, COL_TEXT);

    unsigned elapsed = a.now - p.startMs;
    double speed = elapsed > 500 ? p.done / (elapsed / 1000.0) : 0;
    char stats[160];
    if (p.filesTotal > 0)
        StrFormat(stats, sizeof(stats), "%d de %d arquivos " CH_DOT " %s de %s",
                  p.filesDone, p.filesTotal, FormatBytes(p.done).c_str(), FormatBytes(p.total).c_str());
    else
        StrFormat(stats, sizeof(stats), "%d arquivos " CH_DOT " %s", p.filesDone, FormatBytes(p.done).c_str());
    Gfx_Text(c, g_font_body, x + 32, y + 218, stats, COL_TEXT_DIM);

    // tempo decorrido sempre visível, junto da velocidade e da previsão
    char eta[192];
    std::string clock = App_FormatElapsed(elapsed);
    if (speed > 0 && p.total > p.done && elapsed > 1500)
    {
        unsigned left = (unsigned)((p.total - p.done) / speed);
        if (left < 60) StrFormat(eta, sizeof(eta), "Tempo: %s " CH_DOT " %s/s " CH_DOT " falta menos de um minuto", clock.c_str(), FormatBytes((u64)speed).c_str());
        else StrFormat(eta, sizeof(eta), "Tempo: %s " CH_DOT " %s/s " CH_DOT " faltam cerca de %u min", clock.c_str(), FormatBytes((u64)speed).c_str(), (left + 59) / 60);
    }
    else if (speed > 0)
        StrFormat(eta, sizeof(eta), "Tempo: %s " CH_DOT " %s/s", clock.c_str(), FormatBytes((u64)speed).c_str());
    else
        StrFormat(eta, sizeof(eta), "Tempo: %s", clock.c_str());
    Gfx_Text(c, g_font_body_b, x + 32, y + 250, eta, COL_TEXT);

    if (!p.cancel && !p.waiting)
        Gfx_Hint(c, x + 32, y + h - 34, "B", "Cancelar", COL_TEXT_DIM);
}

static void DrawResult(Canvas& c, App& a)
{
    int w = 680, h = 320, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
    Card(c, x, y, w, h);
    if (a.resultOk) Gfx_IconCheck(c, x + 58, y + 58, 26, COL_ACCENT_DK);
    else if (a.resultCancelled) Gfx_IconCross(c, x + 58, y + 58, 26, 0xFF7A5A1F);
    else Gfx_IconCross(c, x + 58, y + 58, 26, 0xFF8A2E2A);
    Gfx_Text(c, g_font_head, x + 100, y + 40, a.resultTitle.c_str(), COL_TEXT);
    Gfx_TextWrap(c, g_font_body, x + 32, y + 106, w - 64, 4, a.resultText.c_str(), COL_TEXT_DIM, 4);
    {
        std::string t = "Tempo total: " + App_FormatDuration(a.resultDurationMs);
        Gfx_Text(c, g_font_body_b, x + 32, y + h - 78, t.c_str(), COL_ACCENT);
    }
    int hx = x + 32;
    bool isDir = false;
    if (!a.resultDir.empty() && a.resultDir != a.path && Plat::Exists(a.resultDir, &isDir) && isDir)
        hx = Gfx_Hint(c, hx, y + h - 38, "A", "Abrir pasta", COL_TEXT);
    Gfx_Hint(c, hx, y + h - 38, "B", "Fechar", COL_TEXT);
}

static std::string TimeText(int sec)
{
    if (sec < 0) sec = 0;
    char b[32];
    StrFormat(b, sizeof(b), "%d:%02d", sec / 60, sec % 60);
    return b;
}

static void DrawPlayer(Canvas& c, App& a)
{
    int w = 780, h = 360, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
    Card(c, x, y, w, h);
    Mp3Player* p = a.player;
    Gfx_IconArchive(c, x + 32, y + 28, 64, ItemKindColor(KIND_MP3), "MP3");
    std::string title = p && !p->title.empty() ? p->title : a.playerItem.name;
    Gfx_TextFit(c, g_font_head, x + 112, y + 30, w - 150, title.c_str(), COL_TEXT);
    std::string sub = p && !p->artist.empty() ? p->artist : a.playerItem.name;
    Gfx_TextFit(c, g_font_body, x + 112, y + 68, w - 150, sub.c_str(), COL_TEXT_DIM);

    int pos = p ? p->positionSec : 0;
    int dur = p ? p->durationSec : 0;
    double frac = dur > 0 ? (double)pos / (double)dur : 0.0;
    if (frac > 1) frac = 1;
    Gfx_ProgressBar(c, x + 32, y + 150, w - 64, 14, frac, 0xFF262D38, COL_ACCENT);
    Gfx_Text(c, g_font_body_b, x + 32, y + 178, TimeText(pos).c_str(), COL_TEXT);
    Gfx_TextRight(c, g_font_body, x + w - 32, y + 178,
                  dur > 0 ? TimeText(dur).c_str() : "--:--", COL_TEXT_DIM);

    char info[128] = "";
    if (p && p->hz > 0)
        StrFormat(info, sizeof(info), "%d kHz " CH_DOT " %d kbps " CH_DOT " %s",
                  p->hz / 1000, p->bitrateKbps, p->channels == 1 ? "mono" : "estéreo");
    Gfx_Text(c, g_font_small, x + 32, y + 216, info, COL_TEXT_FAINT);
    Gfx_Text(c, g_font_body_b, x + 32, y + 244,
             p && p->paused ? "Pausado" : "Tocando", p && p->paused ? COL_WARN : COL_ACCENT);

    int hx = x + 32;
    hx = Gfx_Hint(c, hx, y + h - 38, "A", p && p->paused ? "Continuar" : "Pausar", COL_TEXT);
    hx = Gfx_Text(c, g_font_small, hx, y + h - 38 - g_font_small.lineHeight / 2,
                  "Esq/Dir: voltar/avançar 10s   ", COL_TEXT_DIM);
    Gfx_Hint(c, hx, y + h - 38, "B", "Parar", COL_TEXT);
}

static void DrawCelDialog(Canvas& c, App& a, bool send)
{
    int w = 700, h = 396, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
    Card(c, x, y, w, h);
    Gfx_Text(c, g_font_head, x + 32, y + 26,
             send ? "Enviar para o celular" : "Copiar para o Xbox", COL_TEXT);
    std::string name = send ? a.celSendName : a.celItem.name;
    u64 size = send ? a.celSendSize : a.celItem.size;
    if (!a.celBatchItems.empty())
    {
        char b[64];
        StrFormat(b, sizeof(b), "%d itens selecionados", (int)a.celBatchItems.size());
        name = b;
        size = 0;
        for (size_t i = 0; i < a.celBatchItems.size(); ++i)
            size += a.celBatchItems[i].size;
    }
    Gfx_TextFit(c, g_font_body_b, x + 32, y + 76, w - 64, name.c_str(), COL_TEXT);
    std::string info = FormatBytes(size);
    if (!send && size > 3758096384ull)
        info += " " CH_DOT " maior que 4 GB: vai dividido em partes .001, .002...";
    if (send)
        info += " " CH_DOT " o arquivo do Xbox não é apagado";
    Gfx_TextFit(c, g_font_small, x + 32, y + 106, w - 64, info.c_str(), COL_TEXT_DIM);

    std::string dest = send
        ? (a.celStackPath.empty() || a.celStackPath.back().empty()
               ? std::string("raiz do celular") : a.celStackPath.back())
        : App_CelCopyDest();
    const char* titles[2] = { send ? "Enviar para a pasta atual do celular"
                                   : "Copiar para a pasta atual do Xbox",
                              send ? "Escolher outra pasta no celular"
                                   : "Escolher outra pasta no Xbox" };
    std::string paths[2] = { dest, send ? "Abre a aba Celular para escolher"
                                        : "Volta às abas do Xbox para escolher" };
    for (int i = 0; i < 2; ++i)
    {
        int oy = y + 148 + i * 70;
        bool sel = (a.dialogSel == i);
        Gfx_RoundRect(c, x + 24, oy, w - 48, 60, 12, sel ? COL_SELECT : 0xFF20262F);
        if (sel) Gfx_RoundRectOutline(c, x + 24, oy, w - 48, 60, 12, 2, COL_ACCENT_DK);
        Gfx_ButtonGlyph(c, x + 40, oy + 30, 'A');
        Gfx_TextFit(c, g_font_body_b, x + 82, oy + 6, w - 140, titles[i], COL_TEXT);
        Gfx_TextFit(c, g_font_small, x + 82, oy + 33, w - 140, paths[i].c_str(), COL_TEXT_DIM, true);
    }
    int hx = x + w - 32 - (Gfx_TextWidth(g_font_small, "Cancelar") + 26 + 9);
    Gfx_Hint(c, hx, y + h - 40, "B", "Cancelar", COL_TEXT_DIM);
}

static void DrawText(Canvas& c, App& a)
{
    Card(c, CT_X, CT_Y, CT_W, CT_H);
    const TextDoc& doc = a.textDoc;
    Gfx_IconArchive(c, CT_X + 26, CT_Y + 20, 52, ItemKindColor(KIND_TEXT), "TXT");
    std::string title = doc.name + (a.textDirty ? " *" : "");
    Gfx_TextFit(c, g_font_head, CT_X + 94, CT_Y + 22, CT_W - 130, title.c_str(),
                a.textDirty ? COL_WARN : COL_TEXT);
    int total = (int)doc.lines.size();
    int pct = total > 1 ? a.textSel * 100 / (total - 1) : 100;
    char info[256];
    StrFormat(info, sizeof(info),
              "Arquivo de texto " CH_DOT " %s " CH_DOT " linha %d de %d " CH_DOT " %d%%",
              FormatBytes(doc.fileSize).c_str(), a.textSel + 1, total, pct);
    std::string infoText = info;
    if (doc.truncated)
        infoText += " " CH_DOT " grande demais: primeiros 8 MB, só leitura";
    else if (a.textDirty)
        infoText += " " CH_DOT " alterado, não salvo";
    Gfx_TextFit(c, g_font_small, CT_X + 94, CT_Y + 58, CT_W - 130,
                infoText.c_str(), a.textDirty ? COL_WARN : COL_TEXT_DIM);
    Gfx_Fill(c, CT_X + 24, CT_Y + 88, CT_W - 48, 1, COL_LINE);

    int vis = Ui_TextRows();
    int rowsBottom = CT_ROWS_Y + vis * TX_ROW_H;
    Gfx_SetClip(c, CT_X, CT_ROWS_Y - 4, CT_W, rowsBottom - CT_ROWS_Y + 8);
    for (int r = 0; r < vis && a.textScroll + r < (int)a.textDisplay.size(); ++r)
    {
        int idx = a.textScroll + r;
        const TextDisplayLine& dl = a.textDisplay[idx];
        int y = CT_ROWS_Y + r * TX_ROW_H;
        bool selected = dl.logical == a.textSel;
        if (selected)
        {
            Gfx_RoundRect(c, CT_X + 14, y, CT_W - 44, TX_ROW_H - 2, 6, COL_SELECT);
            if (dl.first)
                Gfx_RoundRect(c, CT_X + 14, y + 5, 4, TX_ROW_H - 12, 2, COL_ACCENT);
        }
        else if (dl.logical & 1)
            Gfx_RoundRect(c, CT_X + 14, y, CT_W - 44, TX_ROW_H - 2, 6, COL_ROW_ALT);
        if (dl.first)
        {
            char num[24];
            StrFormat(num, sizeof(num), "%d", dl.logical + 1);
            Gfx_TextRight(c, g_font_small, CT_X + 84, y + 3, num,
                          selected ? COL_ACCENT : COL_TEXT_FAINT);
        }
        Gfx_Text(c, selected ? g_font_body_b : g_font_body, CT_X + 104, y,
                 dl.text.c_str(), COL_TEXT);
    }
    Gfx_ResetClip(c);

    int n = (int)a.textDisplay.size();
    if (n > vis)
    {
        int trackH = vis * TX_ROW_H;
        int thumbH = trackH * vis / n;
        if (thumbH < 30) thumbH = 30;
        int thumbY = CT_ROWS_Y + (trackH - thumbH) * a.textScroll / (n - vis);
        Gfx_RoundRect(c, CT_X + CT_W - 20, CT_ROWS_Y, 5, trackH, 2, 0xFF222831);
        Gfx_RoundRect(c, CT_X + CT_W - 20, thumbY, 5, thumbH, 2, 0xFF4A5462);
    }

    int hy = CT_Y + CT_H - 34;
    int hx = CT_X + 28;
    if (!doc.truncated)
    {
        hx = Gfx_Hint(c, hx, hy, "A", "Editar linha", COL_TEXT_DIM);
        hx = Gfx_Hint(c, hx, hy, "X", "Nova linha", COL_TEXT_DIM);
        hx = Gfx_Hint(c, hx, hy, "START", "Salvar", COL_TEXT_DIM);
    }
    Gfx_Hint(c, hx, hy, "B", "Voltar", COL_TEXT_DIM);
    char pos[64];
    StrFormat(pos, sizeof(pos), "linha %d de %d", a.textSel + 1, total);
    Gfx_TextRight(c, g_font_small, CT_X + CT_W - 28,
                  hy - g_font_small.lineHeight / 2, pos, COL_TEXT_FAINT);
}

static void DrawMenu(Canvas& c, App& a)
{
    int n = App_MenuCount();
    int w = 440, h = 110 + n * 54 + 50, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
    Card(c, x, y, w, h);
    Gfx_Text(c, g_font_head, x + 32, y + 26, "Menu", COL_TEXT);
    for (int i = 0; i < n; ++i)
    {
        int iy = y + 84 + i * 54;
        if (i == a.menuSel)
        {
            Gfx_RoundRect(c, x + 18, iy, w - 36, 46, 12, COL_SELECT);
            Gfx_RoundRect(c, x + 18, iy + 10, 4, 26, 2, COL_ACCENT);
        }
        Gfx_Text(c, i == a.menuSel ? g_font_body_b : g_font_body, x + 38, iy + 9, App_MenuItem(i),
                 i == n - 1 ? COL_ERROR : COL_TEXT);
    }
    int hx = Gfx_Hint(c, x + 32, y + h - 36, "A", "Escolher", COL_TEXT_DIM);
    Gfx_Hint(c, hx, y + h - 36, "B", "Fechar", COL_TEXT_DIM);
}

static void DrawAbout(Canvas& c, App& a)
{
    int w = 760, h = 465, x = (SCREEN_W - w) / 2, y = (SCREEN_H - h) / 2;
    Card(c, x, y, w, h);
    DrawLogo(c, x + 32, y + 30, 52);
    Gfx_Text(c, g_font_title, x + 100, y + 30, APP_NAME " " APP_VERSION, COL_TEXT);
    Gfx_Text(c, g_font_body_b, x + 100, y + 68, "Feito por " APP_AUTHOR, COL_ACCENT);
    Gfx_Text(c, g_font_body_b, x + 100, y + 94, "Instagram: " APP_INSTAGRAM, COL_TEXT);
    int ty = y + 140;
    ty += (g_font_body.lineHeight + 4) * Gfx_TextWrap(c, g_font_body, x + 32, ty, w - 64, 2,
        "Extrai compactados, gerencia arquivos e copia do celular pelo cabo USB.",
        COL_TEXT, 4) + 16;
    Gfx_Text(c, g_font_small_b, x + 32, ty, "Componentes de código aberto", COL_TEXT_DIM);
    ty += 28;
    // O aviso do UnRAR fica no original em inglês: é o texto que a licença pede.
    const char* lines[] = {
        "UnRAR " CH_DOT " Copyright Alexander Roshal. UnRAR source code may not be used to",
        "develop a RAR (WinRAR) compatible archiver.",
        "LZMA SDK (Igor Pavlov) " CH_DOT " zlib (Gailly e Adler) " CH_DOT " minimp3 (lieff, CC0)",
        "Fonte Noto Sans " CH_DOT " The Noto Project Authors, SIL OFL 1.1" };
    for (int i = 0; i < 4; ++i, ty += 24)
        Gfx_Text(c, g_font_small, x + 32, ty, lines[i], COL_TEXT_DIM);
    std::string drives = "Unidades: " + Plat::DriveReport();
    Gfx_TextFit(c, g_font_small, x + 32, ty + 8, w - 64, drives.c_str(), COL_TEXT_FAINT);
    std::string logLine = "X seleciona vários itens " CH_DOT " log na pasta do app: " +
                          (Log_Path().empty() ? std::string("MKZip.log") : Log_Path());
    Gfx_TextFit(c, g_font_small, x + 32, ty + 34, w - 64,
                logLine.c_str(), COL_TEXT_FAINT);
    Gfx_Hint(c, x + 32, y + h - 38, "B", "Fechar", COL_TEXT_DIM);
}

void Ui_Draw(Canvas& c, App& a)
{
    DrawBackground(c);
    DrawHeader(c, a);
    DrawList(c, a);
    DrawDetails(c, a);
    DrawHints(c, a);
    DrawToast(c, a);

    switch (a.mode)
    {
    case MODE_FILEMENU:
    {
        Dim(c);
        const FileItem* it = App_Selected();
        std::string title = it ? it->name : a.path;
        std::string sub = it ? (it->kind != KIND_OTHER ? std::string(ItemKindDescription(it->kind))
                                : it->isDir ? std::string("Pasta")
                                : ArcTypeDescriptionFor(it->arc, it->splitPart))
                             : std::string("Pasta vazia");
        if (it && !it->isDir) sub += " " CH_DOT " " + FormatBytes(it->size);
        if (!a.marked.empty())
        {
            char b[64];
            StrFormat(b, sizeof(b), "%d itens selecionados", (int)a.marked.size());
            title = b;
            sub = "Ações em lote (X marca/desmarca)";
        }
        DrawContextMenu(c, a, title, sub);
        break;
    }
    case MODE_CONTENT:
        Dim(c);
        DrawContent(c, a);
        break;
    case MODE_CONTENTMENU:
    {
        Dim(c);
        DrawContent(c, a);
        Dim(c);
        std::string title = a.contentItem.name;
        std::string sub = "Conteúdo do compactado";
        if (a.contentSel >= 0 && a.contentSel < (int)a.contentEntries.size())
        {
            const ArcEntry& e = a.contentEntries[a.contentSel];
            title = PathName(e.name);
            sub = e.isDir ? "Pasta dentro do compactado"
                          : ("Arquivo " CH_DOT " " + FormatBytes(e.size));
        }
        DrawContextMenu(c, a, title, sub);
        break;
    }
    case MODE_MENU:     Dim(c); DrawMenu(c, a); break;
    case MODE_TEXT:     Dim(c); DrawText(c, a); break;
    case MODE_PLAYER:   Dim(c); DrawPlayer(c, a); break;
    case MODE_ABOUT:    Dim(c); DrawAbout(c, a); break;
    case MODE_PROGRESS: Dim(c); DrawProgress(c, a); break;
    case MODE_RESULT:   Dim(c); DrawResult(c, a); break;
    case MODE_DIALOG:
        Dim(c);
        if (a.dialog == DLG_EXTRACT) DrawExtractDialog(c, a);
        else if (a.dialog == DLG_CEL_COPY) DrawCelDialog(c, a, false);
        else if (a.dialog == DLG_CEL_SEND) DrawCelDialog(c, a, true);
        else if (a.dialog == DLG_LAUNCH)
        {
            std::string text = "Executar ";
            if (a.launchItem.kind == KIND_GOD && a.launchItem.god.valid &&
                !a.launchItem.god.title.empty())
                text += a.launchItem.god.title;
            else
                text += a.launchItem.name;
            text += "? O MKZip fecha e o jogo/programa assume a tela.";
            if (a.launchItem.kind == KIND_GOD && a.launchItem.god.valid)
                text += "\nTitle ID " + TitleIdText(a.launchItem.god.titleId) + ".";
            DrawSimpleDialog(c, "Executar?", text, "Executar", "Cancelar", COL_ACCENT);
        }
        else if (a.dialog == DLG_EXIT)
            DrawSimpleDialog(c, "Sair do MKZip?", "Você volta para a Dash (o Aurora).",
                             "Sair", "Ficar", COL_ERROR);
        else if (a.dialog == DLG_DELETE)
        {
            const FileItem* it = App_Selected();
            std::string text;
            if (!a.marked.empty())
            {
                char b[128];
                StrFormat(b, sizeof(b),
                          "Excluir %d itens selecionados, com tudo que há dentro das pastas? Não tem volta.",
                          (int)a.marked.size());
                text = b;
            }
            else
            {
                text = "Excluir ";
                text += it ? it->name : std::string();
                text += it && it->isDir
                    ? " e tudo que há dentro dela? Não tem volta."
                    : "? Não tem volta.";
            }
            DrawSimpleDialog(c, "Excluir?", text, "Excluir", "Cancelar", COL_ERROR);
        }
        else if (a.dialog == DLG_CANCEL)
        {
            DrawProgress(c, a);
            Dim(c);
            bool copy = (a.fileJob && a.fileJob->op == FILEOP_COPY) || a.celOpActive;
            bool move = a.fileJob && a.fileJob->op == FILEOP_MOVE;
            bool del = a.fileJob && a.fileJob->op == FILEOP_DELETE;
            DrawSimpleDialog(c,
                             del ? "Cancelar a exclusão?" : move ? "Cancelar o mover?"
                                 : copy ? "Cancelar a cópia?" : "Cancelar a extração?",
                             del ? "O que já foi excluído não volta. O resto fica como está."
                                 : move ? "O original fica onde está: nada é apagado antes da cópia conferir."
                                 : copy ? "O que já foi copiado fica. O arquivo sendo copiado agora é apagado."
                                        : "Os arquivos já extraídos ficam. O arquivo sendo gravado agora é apagado.",
                             del ? "Cancelar exclusão" : move ? "Cancelar o mover"
                                 : copy ? "Cancelar cópia" : "Cancelar extração",
                             "Continuar", COL_WARN);
        }
        else if (a.dialog == DLG_MOVE)
            DrawSimpleDialog(c, "Mover para outra unidade?",
                             "Mover " + a.clipName + " para " + a.path +
                             "? Como é outra unidade, o MKZip copia primeiro, "
                             "confere e só depois apaga o original de cada item.",
                             "Mover", "Cancelar", COL_WARN);
        else if (a.dialog == DLG_TEXT_SAVE)
        {
            DrawText(c, a);
            Dim(c);
            DrawSimpleDialog(c, "Salvar alterações?",
                             "Grava " + a.textDoc.name + " com as alterações. "
                             "O arquivo atual vira " + a.textDoc.name +
                             ".bak, então dá para voltar atrás.",
                             "Salvar", "Cancelar", COL_ACCENT);
        }
        else if (a.dialog == DLG_TEXT_EXIT)
        {
            DrawText(c, a);
            Dim(c);
            DrawSimpleDialog(c, "Alterações não salvas",
                             a.textDoc.name + " foi alterado e ainda não foi "
                             "salvo. Salvar antes de voltar?",
                             "Salvar e voltar", "Continuar editando", COL_WARN,
                             "Descartar");
        }
        else if (a.dialog == DLG_MESSAGE)
        {
            if (a.messageReturn == MODE_TEXT) { DrawText(c, a); Dim(c); }
            DrawSimpleDialog(c, a.dialogTitle.c_str(), a.dialogText, "OK", 0, COL_ACCENT);
        }
        break;
    default: break;
    }
}
