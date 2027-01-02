#pragma once
#include <QColor>
#include <QObject>

namespace flippad::papercraft {

// O TEMA das telas (o tipo `Theme` da QML): as cores do papel, as medidas e os tempos dos movimentos. Os nomes são os do tema da
// versão anterior, para as telas reaproveitadas usarem estas cores sem mudança. Cada componente cria o seu (`Theme {}`); aqui
// ele só aponta para uma tabela, e trocar de tema (Acessibilidade > Visão) muda todas as telas na hora. As cores de cada tema
// estão em Theme.cpp:
//   papel      o ateliê de sempre: kraft, cartolina, folhas de caderno e madeira clara
//   claro      o mesmo ateliê com papéis mais claros e tinta mais escura
//   contraste  papel branco, tinta preta, contornos firmes
//   noite      papel escuro, tinta clara, contornos firmes
class Theme : public QObject {
    Q_OBJECT
    Q_PROPERTY(QColor cream READ cream NOTIFY changed)  // folha de papel creme (painéis)
    Q_PROPERTY(QColor creamDark READ creamDark NOTIFY changed)  // papel mais escuro (faixas, campos)
    Q_PROPERTY(QColor panel READ panel NOTIFY changed)  // cartolina dos painéis
    Q_PROPERTY(QColor panelEdge READ panelEdge NOTIFY changed)  // o fio do papel (borda dos cartões)
    Q_PROPERTY(QColor pencil READ pencil NOTIFY changed)  // fio mais marcado (divisões)
    Q_PROPERTY(QColor ink READ ink NOTIFY changed)  // texto: marrom-grafite quente
    Q_PROPERTY(QColor inkSoft READ inkSoft NOTIFY changed)  // texto secundário
    Q_PROPERTY(QColor blue READ blue NOTIFY changed)  // o azul das referências (papel tingido, não neon)
    Q_PROPERTY(QColor blueDark READ blueDark NOTIFY changed)
    Q_PROPERTY(QColor blueSoft READ blueSoft NOTIFY changed)
    Q_PROPERTY(QColor orange READ orange NOTIFY changed)  // laranja da marca
    Q_PROPERTY(QColor orangeSoft READ orangeSoft NOTIFY changed)
    Q_PROPERTY(QColor paper READ paper NOTIFY changed)  // papel dos botões e cartões (creme claro)
    Q_PROPERTY(QColor gridLine READ gridLine NOTIFY changed)
    Q_PROPERTY(QColor ruled READ ruled NOTIFY changed)  // pauta do caderno (timeline)
    Q_PROPERTY(QColor margin READ margin NOTIFY changed)  // margem vermelha do caderno
    Q_PROPERTY(QColor danger READ danger NOTIFY changed)
    Q_PROPERTY(QColor desk READ desk NOTIFY changed)  // o papelão kraft da mesa...
    Q_PROPERTY(QColor deskDark READ deskDark NOTIFY changed)  // ...e as fibras
    Q_PROPERTY(QColor pencilYellow READ pencilYellow NOTIFY changed)  // tipos de item (Mega Update): a mesma cor na timeline, nas camadas e nos painéis
    Q_PROPERTY(QColor mediaImage READ mediaImage NOTIFY changed)  // verde-claro: imagem
    Q_PROPERTY(QColor mediaVideo READ mediaVideo NOTIFY changed)  // rosa pastel: vídeo
    Q_PROPERTY(QColor iconInk READ iconInk NOTIFY changed)  // ícones de linha: azul-ardósia
    Q_PROPERTY(QColor tan READ tan NOTIFY changed)  // faixas e encaixes (cabeçalho da timeline, zoom, frame atual)
    Q_PROPERTY(QColor tanDark READ tanDark NOTIFY changed)
    Q_PROPERTY(QColor khaki READ khaki NOTIFY changed)  // etiquetas sobre o Stage (timecode, contador): papel pardo
    Q_PROPERTY(QColor page READ page NOTIFY changed)  // a folha do caderno da timeline
    Q_PROPERTY(QColor wood READ wood NOTIFY changed)  // moldura do Stage: papelão grosso
    Q_PROPERTY(QColor woodDark READ woodDark NOTIFY changed)
    Q_PROPERTY(QColor amber READ amber NOTIFY changed)  // quadro atual na timeline
    Q_PROPERTY(QColor iconFolder READ iconFolder NOTIFY changed)
    Q_PROPERTY(QColor iconSave READ iconSave NOTIFY changed)
    Q_PROPERTY(QColor iconGreen READ iconGreen NOTIFY changed)
    Q_PROPERTY(QColor iconRed READ iconRed NOTIFY changed)
    Q_PROPERTY(QColor iconGear READ iconGear NOTIFY changed)  // --- Mega Update, Parte 3: a paleta do vídeo de referência (papel recortado, caderno de espiral, a estrela)
    Q_PROPERTY(QColor orangePaper READ orangePaper NOTIFY changed)  // papel laranja da abertura e do Teatro
    Q_PROPERTY(QColor orangePaperDark READ orangePaperDark NOTIFY changed)
    Q_PROPERTY(QColor cutInk READ cutInk NOTIFY changed)  // contorno grosso dos recortes (cadernos do Teatro, adesivos)
    Q_PROPERTY(QColor notebook READ notebook NOTIFY changed)  // papel do caderno da logo
    Q_PROPERTY(QColor starYellow READ starYellow NOTIFY changed)  // a estrela
    Q_PROPERTY(QColor starInk READ starInk NOTIFY changed)  // estrela sobre papel claro (contraste suficiente)
    Q_PROPERTY(QColor softGreen READ softGreen NOTIFY changed)
    Q_PROPERTY(QColor pastelPink READ pastelPink NOTIFY changed)
    Q_PROPERTY(QColor skyBlue READ skyBlue NOTIFY changed)
    Q_PROPERTY(QColor action READ action NOTIFY changed)  // ações principais: azul (texto branco com contraste AA)
    Q_PROPERTY(QColor actionEdge READ actionEdge NOTIFY changed)
    Q_PROPERTY(QColor textOnOrange READ textOnOrange NOTIFY changed)  // texto sobre o papel laranja (contraste AA)
    Q_PROPERTY(QColor kindDrawing READ kindDrawing NOTIFY changed)  // desenho
    Q_PROPERTY(QColor kindImage READ kindImage NOTIFY changed)  // imagem
    Q_PROPERTY(QColor kindVideo READ kindVideo NOTIFY changed)  // vídeo
    Q_PROPERTY(QColor kindAudio READ kindAudio NOTIFY changed)  // áudio
    Q_PROPERTY(QColor kindEffects READ kindEffects NOTIFY changed)  // efeitos
    Q_PROPERTY(QColor table READ table NOTIFY changed)  // a mesa: papel artesanal claro
    Q_PROPERTY(QColor board READ board NOTIFY changed)  // a base de papelão do ateliê (mais clara que as bandejas)
    Q_PROPERTY(QColor boardWall READ boardWall NOTIFY changed)
    Q_PROPERTY(QColor kraft READ kraft NOTIFY changed)  // papelão das bandejas, da barra e da capa do caderno
    Q_PROPERTY(QColor kraftWall READ kraftWall NOTIFY changed)
    Q_PROPERTY(QColor kraftFloor READ kraftFloor NOTIFY changed)  // o fundo das bandejas
    Q_PROPERTY(QColor cardWall READ cardWall NOTIFY changed)  // a lateral da cartolina creme
    Q_PROPERTY(QColor blueWall READ blueWall NOTIFY changed)  // a lateral da cartolina azul-clara
    Q_PROPERTY(QColor actionWall READ actionWall NOTIFY changed)
    Q_PROPERTY(QColor label READ label NOTIFY changed)  // etiquetas escuras sobre o Stage
    Q_PROPERTY(QColor wire READ wire NOTIFY changed)  // riscos a lápis no caderno
    Q_PROPERTY(bool night READ night NOTIFY changed)       // tinta clara sobre papel escuro
    Q_PROPERTY(bool contrast READ contrast NOTIFY changed) // um dos temas de alto contraste
    Q_PROPERTY(int radius READ radius CONSTANT)
    Q_PROPERTY(int wall READ wall CONSTANT)                // espessura das estruturas (px)
    // tipografia: uma escala só (títulos, subtítulos, corpo, nome de ferramenta, legenda), com a ampliação dos textos
    Q_PROPERTY(int textTitle READ textTitle NOTIFY changed)
    Q_PROPERTY(int textSubtitle READ textSubtitle NOTIFY changed)
    Q_PROPERTY(int textBody READ textBody NOTIFY changed)
    Q_PROPERTY(int textTool READ textTool NOTIFY changed)
    Q_PROPERTY(int textCaption READ textCaption NOTIFY changed)
    // MOVIMENTO: curto, suave e previsível, sem quique, giro nem escala. "Reduzir animações" zera as durações.
    Q_PROPERTY(bool reduceMotion READ reduceMotion NOTIFY changed)
    Q_PROPERTY(int quick READ quick NOTIFY changed)        // interações comuns (150 a 220 ms)
    Q_PROPERTY(int normal READ normal NOTIFY changed)
public:
    enum Color {
        Cream, CreamDark, Panel, PanelEdge, Pencil, Ink, InkSoft, Blue,
        BlueDark, BlueSoft, Orange, OrangeSoft, Paper, GridLine, Ruled, Margin,
        Danger, Desk, DeskDark, PencilYellow, MediaImage, MediaVideo, IconInk, Tan,
        TanDark, Khaki, Page, Wood, WoodDark, Amber, IconFolder, IconSave,
        IconGreen, IconRed, IconGear, OrangePaper, OrangePaperDark, CutInk, Notebook, StarYellow,
        StarInk, SoftGreen, PastelPink, SkyBlue, Action, ActionEdge, TextOnOrange, KindDrawing,
        KindImage, KindVideo, KindAudio, KindEffects, Table, Board, BoardWall, Kraft,
        KraftWall, KraftFloor, CardWall, BlueWall, ActionWall, Label, Wire,
        ColorCount
    };
    explicit Theme(QObject* parent = nullptr);
    ~Theme() override;

    QColor cream() const { return color(Cream); }
    QColor creamDark() const { return color(CreamDark); }
    QColor panel() const { return color(Panel); }
    QColor panelEdge() const { return color(PanelEdge); }
    QColor pencil() const { return color(Pencil); }
    QColor ink() const { return color(Ink); }
    QColor inkSoft() const { return color(InkSoft); }
    QColor blue() const { return color(Blue); }
    QColor blueDark() const { return color(BlueDark); }
    QColor blueSoft() const { return color(BlueSoft); }
    QColor orange() const { return color(Orange); }
    QColor orangeSoft() const { return color(OrangeSoft); }
    QColor paper() const { return color(Paper); }
    QColor gridLine() const { return color(GridLine); }
    QColor ruled() const { return color(Ruled); }
    QColor margin() const { return color(Margin); }
    QColor danger() const { return color(Danger); }
    QColor desk() const { return color(Desk); }
    QColor deskDark() const { return color(DeskDark); }
    QColor pencilYellow() const { return color(PencilYellow); }
    QColor mediaImage() const { return color(MediaImage); }
    QColor mediaVideo() const { return color(MediaVideo); }
    QColor iconInk() const { return color(IconInk); }
    QColor tan() const { return color(Tan); }
    QColor tanDark() const { return color(TanDark); }
    QColor khaki() const { return color(Khaki); }
    QColor page() const { return color(Page); }
    QColor wood() const { return color(Wood); }
    QColor woodDark() const { return color(WoodDark); }
    QColor amber() const { return color(Amber); }
    QColor iconFolder() const { return color(IconFolder); }
    QColor iconSave() const { return color(IconSave); }
    QColor iconGreen() const { return color(IconGreen); }
    QColor iconRed() const { return color(IconRed); }
    QColor iconGear() const { return color(IconGear); }
    QColor orangePaper() const { return color(OrangePaper); }
    QColor orangePaperDark() const { return color(OrangePaperDark); }
    QColor cutInk() const { return color(CutInk); }
    QColor notebook() const { return color(Notebook); }
    QColor starYellow() const { return color(StarYellow); }
    QColor starInk() const { return color(StarInk); }
    QColor softGreen() const { return color(SoftGreen); }
    QColor pastelPink() const { return color(PastelPink); }
    QColor skyBlue() const { return color(SkyBlue); }
    QColor action() const { return color(Action); }
    QColor actionEdge() const { return color(ActionEdge); }
    QColor textOnOrange() const { return color(TextOnOrange); }
    QColor kindDrawing() const { return color(KindDrawing); }
    QColor kindImage() const { return color(KindImage); }
    QColor kindVideo() const { return color(KindVideo); }
    QColor kindAudio() const { return color(KindAudio); }
    QColor kindEffects() const { return color(KindEffects); }
    QColor table() const { return color(Table); }
    QColor board() const { return color(Board); }
    QColor boardWall() const { return color(BoardWall); }
    QColor kraft() const { return color(Kraft); }
    QColor kraftWall() const { return color(KraftWall); }
    QColor kraftFloor() const { return color(KraftFloor); }
    QColor cardWall() const { return color(CardWall); }
    QColor blueWall() const { return color(BlueWall); }
    QColor actionWall() const { return color(ActionWall); }
    QColor label() const { return color(Label); }
    QColor wire() const { return color(Wire); }
    bool night() const;
    bool contrast() const;
    int radius() const { return 12; }
    int wall() const { return 11; }
    int textTitle() const { return scaled(20); }
    int textSubtitle() const { return scaled(15); }
    int textBody() const { return scaled(13); }
    int textTool() const { return scaled(12); }
    int textCaption() const { return scaled(11); }
    bool reduceMotion() const;
    int quick() const { return reduceMotion() ? 0 : 160; }
    int normal() const { return reduceMotion() ? 0 : 200; }

    // O que vale para todos: quem decide é o AccessService (tema e textos) e o GesturePreferences (movimento).
    static void setLook(const QString& name, double textScale);
    static void setReduceMotion(bool on);
    static QColor colorIn(const QString& look, Color which); // para conferir o contraste nos testes

signals:
    void changed();

private:
    static QColor color(Color which);
    static int scaled(int px);
};

} // namespace flippad::papercraft
