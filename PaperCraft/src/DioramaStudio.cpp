#include "DioramaStudio.h"

#include <QThread>

#include <algorithm>

namespace flippad::papercraft::diorama {

int Studio::workers()
{
    const int cores = QThread::idealThreadCount(); // sobra lugar para a linha principal e a do desenho
    return cores <= 3 ? 1 : cores <= 5 ? 2 : 3;
}

Studio::Studio(double density) : density_(density)
{
    const int count = workers();
    pool_.setMaxThreadCount(count);
    pool_.setExpiryTimeout(200); // terminou, a linha acaba logo
    working_ = count;
    since_.start();
    for (int k = 0; k < count; ++k)
        pool_.start([this] { work(); });
}

Studio::~Studio()
{
    cancel();
    pool_.waitForDone();
}

void Studio::cancel() { cancelled_ = true; }
void Studio::wait() { pool_.waitForDone(); }
bool Studio::done() const { return working_ == 0; }

void Studio::work()
{
    const Plan& todo = plan(); // (quem chegar primeiro faz a lista; os outros esperam por ela)
    const int count = int(todo.order.size());
    for (;;) {
        const int k = next_.fetch_add(1);
        if (k >= count || cancelled_)
            break;
        Skin skin = skinFor(todo.order[size_t(k)], density_);
        QMutexLocker lock(&mutex_);
        skins_.insert(todo.order[size_t(k)], std::move(skin));
        if (ready_.empty())
            ready_.assign(size_t(count), 0);
        ready_[size_t(k)] = 1;
        while (front_ < ready_.size() && ready_[front_])
            ++front_;
    }
    if (--working_ == 0)
        took_ = std::max(1, int(since_.elapsed()));
}

Skin Studio::skin(int image) const
{
    QMutexLocker lock(&mutex_);
    return skins_.value(image);
}

double Studio::paintedUpTo() const
{
    QMutexLocker lock(&mutex_);
    if (ready_.empty()) // ainda na lista
        return -1;
    return front_ < ready_.size() ? plan().firstUse[front_] : 1e9;
}

int Studio::painted() const
{
    QMutexLocker lock(&mutex_);
    return int(skins_.size());
}

} // namespace flippad::papercraft::diorama
