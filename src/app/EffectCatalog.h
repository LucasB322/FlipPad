#pragma once
#include <QList>
#include <QString>

#include "app/SliderControl.h"
#include "domain/Layer.h"

namespace flippad::effectui {

// Mega Update, Parte 2 — o catálogo de efeitos como a INTERFACE mostra: grupos, nomes, uma frase de ajuda, valores
// iniciais úteis, resumo para a lista e os controles deslizantes de cada tipo. As regras dos efeitos (faixas, avaliação
// no quadro, JSON) estão no domínio (domain/Effects.h); a imagem, em drawing/Filters.h.
struct Control {
    QString key; // um campo do efeito ("radius", "period", "boil.amount", ...)
    QString label; // em português (o SliderControl traduz ao mostrar)
    double from, to;
    SliderControl::Scale scale;
    SliderControl::Format format;
};

QList<EffectType> types();                 // na ordem da interface
QStringList groups();                      // "Imagem", "Artísticos", "Animados", "Linha viva" (chaves; a tela traduz)
QString group(EffectType type);
QString label(EffectType type);
QString labelSource(EffectType type); // o texto de fábrica, para guardar (domain/Language.h: keptText)
QString shortLabel(EffectType type);
QString description(EffectType type);
LayerEffect defaults(EffectType type);
QString summary(const LayerEffect& effect);
QList<Control> controls(EffectType type);
double value(const LayerEffect& effect, const QString& key);
void setValue(LayerEffect& effect, const QString& key, double v);

} // namespace flippad::effectui
