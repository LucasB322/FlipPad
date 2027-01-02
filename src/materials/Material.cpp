#include "materials/Material.h"

#include <QHash>
#include <QMutex>
#include <QMutexLocker>

namespace flippad::materials {

namespace {

struct Entry {
    Material material;
    std::shared_ptr<const Tile> tile;
    QMutex building; // dois pincéis do mesmo material não desenham a superfície duas vezes
};

struct Registry {
    QMutex mutex;
    QHash<QString, std::shared_ptr<Entry>> entries;
    QList<QString> order;
    bool filled = false;

    bool insert(Material m) // com o mutex na mão
    {
        if (m.id.isEmpty() || m.name.isEmpty() || !m.build || entries.contains(m.id))
            return false;
        if (m.edgeReach > MaterialSettings::kMaxEdgeReach || m.thickness > MaterialSettings::kMaxThickness)
            return false; // passaria da caixa do traço: a sobra ficaria sem ser desenhada
        m.defaults.id = m.id;
        auto e = std::make_shared<Entry>();
        e->material = std::move(m);
        order.append(e->material.id);
        entries.insert(e->material.id, e);
        return true;
    }
    void fill()
    {
        if (filled)
            return;
        filled = true;
        for (Material& m : paperMaterials())
            insert(std::move(m));
    }
};

Registry& registry()
{
    static Registry r;
    return r;
}

quint32 seedOf(const QString& id)
{
    quint32 h = 2166136261u;
    for (const QChar c : id) {
        h ^= c.unicode();
        h *= 16777619u;
    }
    return h;
}

} // namespace

const Material* find(const QString& id)
{
    if (id.isEmpty())
        return nullptr;
    Registry& r = registry();
    QMutexLocker lock(&r.mutex);
    r.fill();
    const auto it = r.entries.constFind(id);
    return it == r.entries.constEnd() ? nullptr : &(*it)->material; // as entradas nunca saem: o ponteiro vale para sempre
}

QList<const Material*> all()
{
    Registry& r = registry();
    QMutexLocker lock(&r.mutex);
    r.fill();
    QList<const Material*> out;
    for (const QString& id : std::as_const(r.order))
        out.append(&r.entries.value(id)->material);
    return out;
}

bool add(Material material)
{
    Registry& r = registry();
    QMutexLocker lock(&r.mutex);
    r.fill();
    return r.insert(std::move(material));
}

std::shared_ptr<const Tile> tile(const Material& material)
{
    std::shared_ptr<Entry> entry;
    {
        Registry& r = registry();
        QMutexLocker lock(&r.mutex);
        r.fill();
        entry = r.entries.value(material.id);
    }
    if (!entry)
        return nullptr;
    QMutexLocker lock(&entry->building);
    if (!entry->tile) {
        TileBuilder b(seedOf(entry->material.id));
        entry->material.build(b);
        entry->tile = b.finish(entry->material.reliefGain, entry->material.creaseGain);
    }
    return entry->tile;
}

std::shared_ptr<const Tile> edgeNoise()
{
    static const std::shared_ptr<const Tile> noise = [] {
        TileBuilder b(0x51ce5u);
        b.noise(b.tone, 30, 0.62);  // tom: a ondulação larga do recorte à mão
        b.noise(b.tone, 13, 0.38);
        b.noise(b.grain, 6.5, 0.55); // grão: o tremor fino do rasgo
        b.noise(b.grain, 3.2, 0.45);
        b.noise(b.fiber, 2.0, 1.0);  // fibra: os fiapos
        return b.finish(0, 0);
    }();
    return noise;
}

} // namespace flippad::materials
