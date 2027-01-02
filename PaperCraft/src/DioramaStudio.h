#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QMutex>
#include <QThreadPool>

#include <atomic>
#include <memory>
#include <vector>

#include "Diorama.h"

namespace flippad::papercraft::diorama {

// QUEM PINTA AS PEÇAS da maquete: linhas de trabalho próprias, na ordem em que a montagem precisa delas. A linha principal
// está montando a interface e a do desenho está mostrando a cena; nenhuma das duas pinta nada. O relógio da abertura só
// anda até onde já há peças prontas (paintedUpTo), então nada aparece pela metade num aparelho lento.
class Studio {
public:
    explicit Studio(double density);
    ~Studio(); // cancela e espera a peça que estiver na mão
    Studio(const Studio&) = delete;
    Studio& operator=(const Studio&) = delete;

    double density() const { return density_; }
    Skin skin(int image) const;          // imagem nula enquanto a peça não estiver pintada
    double paintedUpTo() const;          // segundos de cena com todas as peças prontas (muito grande: todas)
    bool done() const;                   // não há mais ninguém trabalhando
    int painted() const;
    int tookMs() const { return took_; } // do começo até a última peça (0: ainda não acabou)
    void cancel();                       // não começa mais nenhuma peça (não espera)
    void wait();                         // ferramentas e testes
    static int workers();                // quantas linhas, conforme o aparelho

private:
    void work();
    const double density_;
    mutable QMutex mutex_;
    QHash<int, Skin> skins_;
    std::vector<char> ready_; // na ordem do plano
    size_t front_ = 0;        // a primeira do plano que ainda falta
    std::atomic<int> next_{0};
    std::atomic<bool> cancelled_{false};
    std::atomic<int> working_{0};
    std::atomic<int> took_{0};
    QElapsedTimer since_;
    QThreadPool pool_;
};

} // namespace flippad::papercraft::diorama
