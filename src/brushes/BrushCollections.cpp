#include "brushes/BrushCollections.h"

#include <QMutex>
#include <QMutexLocker>
#include <QStringList>

#include "materials/Material.h"

namespace flippad::brushcollections {

namespace {
struct Shelf {
    QMutex mutex;
    QList<Collection> collections;
};
Shelf& shelf()
{
    static Shelf s;
    return s;
}
} // namespace

bool add(Collection c)
{
    const QString prefix = QStringLiteral("flippad.%1.").arg(c.id);
    if (c.id.isEmpty() || c.category.isEmpty() || c.presets.isEmpty())
        return false;
    QStringList ids;
    for (BrushPreset& p : c.presets) {
        if (!p.id.startsWith(prefix) || p.id.size() == prefix.size() || p.name.isEmpty() || ids.contains(p.id))
            return false;
        ids << p.id;
        p.category = c.category;
        p.builtin = true;
    }
    Shelf& s = shelf();
    QMutexLocker lock(&s.mutex);
    for (const Collection& other : std::as_const(s.collections))
        if (other.id == c.id || other.category == c.category)
            return false;
    s.collections.append(std::move(c));
    return true;
}

QList<Collection> all()
{
    Shelf& s = shelf();
    QMutexLocker lock(&s.mutex);
    return s.collections;
}

Collection fromMaterials(const QString& id, const QString& category, const QStringList& materialIds)
{
    Collection c;
    c.id = id;
    c.category = category;
    for (const QString& materialId : materialIds) {
        const materials::Material* m = materials::find(materialId);
        if (!m)
            continue;
        // "flippad.mat.papel-rasgado@1" -> "flippad.papercraft.papel-rasgado": a versão do desenho não muda o pincel
        QString name = materialId.section(QLatin1Char('@'), 0, 0);
        name = name.section(QLatin1Char('.'), -1);
        BrushPreset p;
        p.id = QStringLiteral("flippad.%1.%2").arg(id, name);
        p.name = m->name;
        p.category = category;
        p.description = m->description;
        p.builtin = true;
        p.stabilization = m->brush.steady;
        BrushSettings& b = p.settings;
        b.engine = BrushEngine::Dab;
        b.width = m->brush.size;
        b.spacing = m->brush.spacing;
        b.pressureSize = m->brush.pressure;
        b.blob = m->brush.closed;
        if (m->brush.strip) {
            b.shape = BrushShape::Square;
            b.followPath = true;
        }
        b.material = m->defaults;
        c.presets.append(p);
    }
    return c;
}

void addPapercraft()
{
    static const bool once = [] {
        QStringList ids;
        for (const materials::Material& m : materials::paperMaterials())
            ids << m.id;
        return add(fromMaterials(QStringLiteral("papercraft"), kPapercraft, ids));
    }();
    Q_UNUSED(once);
}

} // namespace flippad::brushcollections
