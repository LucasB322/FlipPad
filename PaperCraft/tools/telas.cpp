// papercraft_telas: abre o FlipPad PaperCraft numa janela de teste e segue um roteiro lido da entrada padrão, uma ordem por linha.
// Serve para rever muitas telas (idiomas, tamanhos, temas) sem abrir o aplicativo cada vez, e para as imagens da documentação.
//
//   papercraft_telas [--teatro] [LARGURAxALTURA] [idioma] < roteiro.txt
//
//   tamanho 360x720       muda a janela            abrir arquivo.flipad   abre um projeto no editor
//   js <expressão>        roda na Main.qml          espera 300             ms
//   toque <objectName>    clica no controle         tecla F1               aperta uma tecla
//   foto saida.png        grava a janela            confere                textos cortados e botões fora da janela
#include <QGuiApplication>
#include <QKeySequence>
#include <QQmlContext>
#include <QQmlExpression>
#include <QTextStream>

#include <cstdio>

#include "../tests/Rig.h"
#include "LanguageService.h"
#include "PaperCraftTypes.h"
#include "app/QmlTypes.h"

using namespace flippad;
using namespace flippad::papercraft;
using testing::Rig;

namespace {

// O que não se lê inteiro ou saiu da janela: a revisão de cada idioma e tamanho começa por aqui.
void inspect(const Rig& rig, QTextStream& out)
{
    QList<QQuickItem*> all;
    rig.items(rig.window->contentItem(), &all);
    const QRectF window(QPointF(0, 0), QSizeF(rig.window->size()));
    for (QQuickItem* i : std::as_const(all)) {
        if (!i->isVisible() || i->width() < 1)
            continue;
        qreal opacity = 1;
        QRectF seen = i->mapRectToScene(QRectF(0, 0, i->width(), i->height()));
        const QRectF whole = seen;
        for (QQuickItem* p = i; p; p = p->parentItem()) {
            opacity *= p->opacity();
            if (p != i && p->clip())
                seen &= p->mapRectToScene(QRectF(0, 0, p->width(), p->height()));
        }
        if (opacity < 0.1 || seen.width() < 1 || seen.height() < 1)
            continue;
        if (i->inherits("QQuickText") && i->property("truncated").toBool())
            out << "cortado: \"" << i->property("text").toString().left(60).replace(u'\n', u' ') << "\" (" << int(whole.width()) << " px)\n";
        if (i->inherits("QQuickText") && i->property("implicitWidth").toDouble() > i->width() + 1.5 && i->property("elide").toInt() == 3 && i->property("wrapMode").toInt() == 0)
            out << "maior que o lugar: \"" << i->property("text").toString().left(60) << "\"\n";
        if (i->metaObject()->className() && QByteArray(i->metaObject()->className()).startsWith("FlipButton") && !window.adjusted(-2, -2, 2, 2).contains(seen))
            out << "fora da janela: " << i->objectName() << " " << int(whole.x()) << "," << int(whole.y()) << "\n";
    }
}

} // namespace

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("FlipPad"));
    app.setApplicationVersion(QStringLiteral(FLIPPAD_APP_VERSION));
    registerQmlTypes();
    bool theater = false;
    QSize size(1180, 720);
    const auto parse = [](const QString& text) { return QSize(text.section(u'x', 0, 0).toInt(), text.section(u'x', 1).toInt()); };
    for (const QString& a : app.arguments().mid(1)) {
        if (a == QLatin1String("--teatro"))
            theater = true;
        else if (a.contains(u'x') && parse(a).isValid() && parse(a).width() > 0)
            size = parse(a);
        else if (!LanguageService::apply(a))
            std::fprintf(stderr, "idioma desconhecido: %s\n", qPrintable(a));
    }
    Rig rig(false, size, theater);
    if (!rig.window)
        return 1;
    QTextStream in(stdin), out(stdout);
    QString line;
    while (in.readLineInto(&line)) {
        line = line.trimmed();
        const QString order = line.section(u' ', 0, 0), rest = line.section(u' ', 1);
        if (order.isEmpty() || order.startsWith(u'#')) {
            continue;
        } else if (order == QLatin1String("tamanho")) {
            rig.window->resize(parse(rest));
            QTest::qWait(250);
        } else if (order == QLatin1String("abrir")) {
            if (!rig.editor.openProject(rest))
                out << "não abriu: " << rig.editor.lastError() << "\n";
            QTest::qWait(300);
        } else if (order == QLatin1String("js")) {
            QQmlExpression expression(qmlContext(rig.window), rig.window, rest);
            const QVariant value = expression.evaluate();
            if (expression.hasError())
                out << "erro: " << expression.error().toString() << "\n";
            else if (value.isValid() && !value.toString().isEmpty())
                out << rest << " = " << value.toString() << "\n";
            QTest::qWait(60);
        } else if (order == QLatin1String("espera")) {
            QTest::qWait(rest.toInt());
        } else if (order == QLatin1String("toque")) {
            QQmlExpression(qmlContext(rig.window), rig.window, QStringLiteral("Guide.whereIs(\"%1\", true)").arg(rest)).evaluate(); // rola a lista até ele
            QTest::qWait(30);
            if (!rig.click(rest.toUtf8().constData()))
                out << "não achei: " << rest << "\n";
            QTest::qWait(120);
        } else if (order == QLatin1String("tecla")) {
            const QKeySequence keys(rest);
            const int k = keys[0].toCombined();
            QTest::keyClick(rig.window, Qt::Key(k & ~int(Qt::KeyboardModifierMask)), Qt::KeyboardModifiers(k & int(Qt::KeyboardModifierMask)));
            QTest::qWait(80);
        } else if (order == QLatin1String("foto")) {
            QTest::qWait(60);
            if (!rig.window->grabWindow().save(rest))
                out << "não gravou " << rest << "\n";
        } else if (order == QLatin1String("confere")) {
            out << "-- " << rest << "\n";
            inspect(rig, out);
        } else {
            out << "ordem desconhecida: " << line << "\n";
        }
        out.flush();
    }
    return 0;
}
