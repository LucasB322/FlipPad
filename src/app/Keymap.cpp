#include "app/Keymap.h"

#include <QCoreApplication>

#include "app/UiPreferences.h"
#include "domain/Language.h"

namespace flippad {

namespace {
struct ActionDef {
    const char* id;
    const char* label;
    QKeySequence::StandardKey standard; // UnknownKey = usa `fallback`
    const char* fallback;
};

const ActionDef kActions[] = {
    {"playPause", QT_TRANSLATE_NOOP("Keymap", "Tocar / pausar"), QKeySequence::UnknownKey, "Space"},
    {"playFromStart", QT_TRANSLATE_NOOP("Keymap", "Tocar do início"), QKeySequence::UnknownKey, "Shift+Space"},
    {"newFrame", QT_TRANSLATE_NOOP("Keymap", "Novo quadro"), QKeySequence::UnknownKey, "N"},
    {"nextFrame", QT_TRANSLATE_NOOP("Keymap", "Próximo quadro"), QKeySequence::UnknownKey, "Right"},
    {"previousFrame", QT_TRANSLATE_NOOP("Keymap", "Quadro anterior"), QKeySequence::UnknownKey, "Left"},
    {"undo", QT_TRANSLATE_NOOP("Keymap", "Desfazer"), QKeySequence::Undo, "Ctrl+Z"},
    {"redo", QT_TRANSLATE_NOOP("Keymap", "Refazer"), QKeySequence::Redo, "Ctrl+Shift+Z"},
    {"brush", QT_TRANSLATE_NOOP("Keymap", "Pincel"), QKeySequence::UnknownKey, "B"},
    {"eraser", QT_TRANSLATE_NOOP("Keymap", "Borracha"), QKeySequence::UnknownKey, "E"},
    {"select", QT_TRANSLATE_NOOP("Keymap", "Seleção"), QKeySequence::UnknownKey, "M"},
    {"transform", QT_TRANSLATE_NOOP("Keymap", "Transformar"), QKeySequence::UnknownKey, "Ctrl+T"},
    {"zoomIn", QT_TRANSLATE_NOOP("Keymap", "Aproximar (zoom +)"), QKeySequence::UnknownKey, "Ctrl+="},
    {"zoomOut", QT_TRANSLATE_NOOP("Keymap", "Afastar (zoom −)"), QKeySequence::UnknownKey, "Ctrl+-"},
    {"fit", QT_TRANSLATE_NOOP("Keymap", "Ajustar à tela"), QKeySequence::UnknownKey, "0"},
    {"rotateReset", QT_TRANSLATE_NOOP("Keymap", "Endireitar a vista"), QKeySequence::UnknownKey, "R"},
    {"fullscreen", QT_TRANSLATE_NOOP("Keymap", "Modo Flipbook (tela cheia)"), QKeySequence::UnknownKey, "F"},
    {"theater", QT_TRANSLATE_NOOP("Keymap", "Voltar ao Theater (projetos)"), QKeySequence::UnknownKey, "Ctrl+O"},
};

const ActionDef* def(const QString& id)
{
    for (const ActionDef& a : kActions)
        if (id == QLatin1String(a.id))
            return &a;
    return nullptr;
}

constexpr const char* kGroup = "atalhos/";
} // namespace

const QHash<QString, QString>& Keymap::reserved()
{
    static const QHash<QString, QString> table = [] {
        QHash<QString, QString> t;
        const auto add = [&t](const char* seq, const char* what) { t.insert(normalized(QString::fromLatin1(seq)), QString::fromUtf8(what)); };
        add("Ctrl+S", "Salvar");
        add("Ctrl+C", "Copiar quadros");
        add("Ctrl+X", "Recortar quadros");
        add("Ctrl+V", "Colar quadros");
        add("Ctrl+A", "Selecionar todos os quadros");
        add("Ctrl+D", "Duplicar quadros");
        add("Delete", "Excluir quadros");
        add("Backspace", "Excluir quadros");
        add("Shift+Left", "Estender a seleção de quadros");
        add("Shift+Right", "Estender a seleção de quadros");
        add("Alt+Left", "Mover quadros");
        add("Alt+Right", "Mover quadros");
        add("Shift+H", "Espelhar na horizontal");
        add("Shift+V", "Espelhar na vertical");
        add("+", "Exposição +1");
        add("=", "Exposição +1");
        add("-", "Exposição −1");
        add("Home", "Primeiro quadro");
        add("End", "Último quadro");
        add("S", "Misturar");
        add("I", "Conta-gotas");
        add("[", "Pincel menor");
        add("]", "Pincel maior");
        add("V", "Mover desenho");
        add("H", "Mão");
        add("Esc", "Cancelar / sair");
        add("Return", "Confirmar");
        add("Enter", "Confirmar");
        add("Ctrl+Shift+A", "Selecionar tudo (pixels)");
        add("Ctrl+Shift+D", "Limpar a seleção");
        add("Ctrl+Shift+I", "Inverter a seleção");
        add("Up", "Mover a seleção (transformar)");
        add("Down", "Mover a seleção (transformar)");
        add("Shift+Up", "Mover a seleção (transformar)");
        add("Shift+Down", "Mover a seleção (transformar)");
        add(",", "Girar a seleção");
        add(".", "Girar a seleção");
        return t;
    }();
    return table;
}

Keymap::Keymap(const QString& iniPath, QObject* parent)
    : QObject(parent)
    , settings_(std::make_unique<QSettings>(iniPath.isEmpty() ? UiPreferences::defaultPath() : iniPath, QSettings::IniFormat))
{
    onLanguageChange(this, &Keymap::changed);
    onLanguageChange(this, [this] { setStatus(QString()); }); // um aviso antigo não fica no idioma de antes
    for (const QString& id : actionIds()) {
        const QVariant stored = settings_->value(QLatin1String(kGroup) + id);
        QString seq = defaultFor(id);
        if (stored.isValid()) {
            const QString text = stored.toString();
            if (text.isEmpty() || text == QLatin1String("none"))
                seq.clear(); // o usuário tirou o atalho
            else if (!normalized(text).isEmpty() && !reserved().contains(normalized(text)))
                seq = normalized(text);
        }
        current_.insert(id, seq);
    }
    // arquivo editado à mão com a mesma tecla em duas ações: a segunda volta ao padrão (ou fica sem, se o padrão também colide)
    QHash<QString, QString> used;
    for (const QString& id : actionIds()) {
        QString& seq = current_[id];
        if (seq.isEmpty())
            continue;
        if (used.contains(seq)) {
            const QString d = defaultFor(id);
            seq = used.contains(d) ? QString() : d;
        }
        if (!seq.isEmpty())
            used.insert(seq, id);
    }
}

Keymap::~Keymap()
{
    settings_->sync();
}

QStringList Keymap::actionIds()
{
    QStringList ids;
    for (const ActionDef& a : kActions)
        ids << QString::fromLatin1(a.id);
    return ids;
}

QString Keymap::labelFor(const QString& id)
{
    const ActionDef* a = def(id);
    return a ? QCoreApplication::translate("Keymap", a->label) : QString();
}

QString Keymap::defaultFor(const QString& id)
{
    const ActionDef* a = def(id);
    if (!a)
        return {};
    if (a->standard != QKeySequence::UnknownKey) {
        const QList<QKeySequence> keys = QKeySequence::keyBindings(a->standard);
        if (!keys.isEmpty())
            return normalized(keys.first().toString(QKeySequence::PortableText));
    }
    return normalized(QString::fromLatin1(a->fallback));
}

QStringList Keymap::standardAlternates(const QString& id)
{
    const ActionDef* a = def(id);
    QStringList out;
    if (!a || a->standard == QKeySequence::UnknownKey)
        return out;
    const QList<QKeySequence> keys = QKeySequence::keyBindings(a->standard);
    for (int i = 1; i < keys.size(); ++i) {
        const QString s = normalized(keys[i].toString(QKeySequence::PortableText));
        if (!s.isEmpty() && !reserved().contains(s))
            out << s;
    }
    return out;
}

QStringList Keymap::bindingsOf(const QString& id) const
{
    const QString seq = current_.value(id);
    if (seq.isEmpty())
        return {};
    QStringList out{seq};
    if (seq == defaultFor(id))
        out << standardAlternates(id);
    return out;
}

QVariantMap Keymap::allSequences() const
{
    QVariantMap m;
    for (const QString& id : actionIds())
        m.insert(id, bindingsOf(id));
    return m;
}

QString Keymap::normalized(const QString& text)
{
    const QKeySequence k = QKeySequence::fromString(text.trimmed(), QKeySequence::PortableText);
    if (k.count() != 1 || k[0].key() == Qt::Key_unknown || k[0].key() == 0)
        return {};
    return k.toString(QKeySequence::PortableText);
}

QString Keymap::fromKey(int key, int modifiers)
{
    switch (key) {
    case Qt::Key_Shift:
    case Qt::Key_Control:
    case Qt::Key_Alt:
    case Qt::Key_AltGr:
    case Qt::Key_Meta:
    case Qt::Key_CapsLock:
    case Qt::Key_NumLock:
    case Qt::Key_unknown:
    case 0:
        return {};
    default:
        break;
    }
    Qt::KeyboardModifiers mods = Qt::KeyboardModifiers(modifiers) & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    // símbolos que já pedem Shift no teclado (+, ?, !...): o Shift faz parte da tecla, não do atalho
    const bool symbol = (key >= 0x21 && key <= 0x2f) || (key >= 0x3a && key <= 0x40) || (key >= 0x5b && key <= 0x60) || (key >= 0x7b && key <= 0x7e);
    if (symbol)
        mods &= ~Qt::ShiftModifier;
    return QKeySequence(QKeyCombination(mods, Qt::Key(key))).toString(QKeySequence::PortableText);
}

QString Keymap::nativeText(const QString& portable)
{
    // texto do sistema (no macOS, ⌘ ⇧ ⌥), com os nomes das teclas mais comuns no idioma do aplicativo
    QStringList parts = QKeySequence::fromString(portable, QKeySequence::PortableText).toString(QKeySequence::NativeText).split(QLatin1Char('+'));
    const QHash<QString, QString> names = {
        {QStringLiteral("Space"), tr("Espaço")},             {QStringLiteral("Right"), QStringLiteral("→")},
        {QStringLiteral("Left"), QStringLiteral("←")},       {QStringLiteral("Up"), QStringLiteral("↑")},
        {QStringLiteral("Down"), QStringLiteral("↓")},       {QStringLiteral("Return"), tr("Enter")},
        {QStringLiteral("Backspace"), QStringLiteral("⌫")},  {QStringLiteral("Del"), tr("Delete")},
        {QStringLiteral("Ctrl"), tr("Ctrl")},                {QStringLiteral("Shift"), tr("Shift")},
        {QStringLiteral("Esc"), tr("Esc")},
    };
    for (QString& p : parts)
        p = names.value(p, p);
    return parts.join(QLatin1Char('+'));
}

QVariantMap Keymap::sequences() const
{
    QVariantMap m;
    for (auto it = current_.cbegin(); it != current_.cend(); ++it)
        m.insert(it.key(), it.value());
    return m;
}

QVariantList Keymap::actions() const
{
    QVariantList out;
    for (const QString& id : actionIds()) {
        QVariantMap m;
        m.insert(QStringLiteral("id"), id);
        m.insert(QStringLiteral("label"), labelFor(id));
        m.insert(QStringLiteral("sequence"), current_.value(id));
        m.insert(QStringLiteral("text"), current_.value(id).isEmpty() ? tr("(sem atalho)") : nativeText(current_.value(id)));
        m.insert(QStringLiteral("isDefault"), current_.value(id) == defaultFor(id));
        out << m;
    }
    return out;
}

QString Keymap::conflict(const QString& id, const QString& sequence) const
{
    const QString seq = normalized(sequence);
    if (seq.isEmpty())
        return {};
    if (reserved().contains(seq))
        return reserved().value(seq);
    for (const QString& other : actionIds())
        if (other != id && bindingsOf(other).contains(seq))
            return labelFor(other);
    return {};
}

bool Keymap::assign(const QString& id, const QString& sequence)
{
    if (!def(id))
        return false;
    const QString seq = normalized(sequence);
    if (seq.isEmpty()) {
        setStatus(tr("Atalho inválido."));
        return false;
    }
    const QString who = conflict(id, seq);
    if (!who.isEmpty()) {
        setStatus(tr("%1 já é usado por \"%2\".").arg(nativeText(seq), who));
        return false;
    }
    setStatus(QString());
    if (current_.value(id) == seq)
        return true;
    current_[id] = seq;
    save();
    emit changed();
    return true;
}

void Keymap::clear(const QString& id)
{
    if (!def(id) || current_.value(id).isEmpty())
        return;
    current_[id].clear();
    save();
    emit changed();
}

void Keymap::reset(const QString& id)
{
    if (!def(id))
        return;
    const QString d = defaultFor(id);
    const QString who = conflict(id, d);
    if (!who.isEmpty()) { // o padrão agora é de outra ação (o usuário pôs lá): avisa em vez de duplicar
        setStatus(tr("O padrão %1 está com \"%2\".").arg(nativeText(d), who));
        return;
    }
    setStatus(QString());
    if (current_.value(id) == d)
        return;
    current_[id] = d;
    save();
    emit changed();
}

void Keymap::resetAll()
{
    for (const QString& id : actionIds())
        current_[id] = defaultFor(id);
    setStatus(QString());
    save();
    emit changed();
}

void Keymap::startRecording(const QString& id)
{
    if (!def(id) || recording_ == id)
        return;
    recording_ = id;
    setStatus(tr("Pressione as teclas para \"%1\" (Esc cancela).").arg(labelFor(id)));
    emit recordingChanged();
}

void Keymap::cancelRecording()
{
    if (recording_.isEmpty())
        return;
    recording_.clear();
    setStatus(QString());
    emit recordingChanged();
}

bool Keymap::recordKey(int key, int modifiers)
{
    if (recording_.isEmpty())
        return false;
    if (key == Qt::Key_Escape && (modifiers & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) == 0) {
        cancelRecording();
        return true;
    }
    const QString seq = fromKey(key, modifiers);
    if (seq.isEmpty())
        return true; // só um modificador: espera a tecla
    const QString id = recording_;
    recording_.clear();
    emit recordingChanged();
    assign(id, seq);
    return true;
}

void Keymap::setStatus(const QString& s)
{
    if (s == status_)
        return;
    status_ = s;
    emit statusChanged();
}

void Keymap::save()
{
    settings_->remove(QLatin1String("atalhos"));
    for (const QString& id : actionIds()) {
        const QString seq = current_.value(id);
        if (seq == defaultFor(id))
            continue; // só o que mudou
        settings_->setValue(QLatin1String(kGroup) + id, seq.isEmpty() ? QStringLiteral("none") : seq);
    }
    settings_->sync();
}

} // namespace flippad
