#pragma once
#include <chrono>

#include <QtGlobal>

namespace flippad {

// Relógio injetável: a reprodução usa o relógio monotônico do sistema; os testes
// usam um relógio falso para verificar o tempo de forma determinística.
class IClock {
public:
    virtual ~IClock() = default;
    virtual qint64 nowNs() const = 0;
};

class SteadyClock : public IClock {
public:
    qint64 nowNs() const override
    {
        using namespace std::chrono;
        return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
    }
};

} // namespace flippad
