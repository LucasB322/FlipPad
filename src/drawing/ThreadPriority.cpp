#include "drawing/ThreadPriority.h"

#include <QtGlobal>

#if defined(Q_OS_LINUX) || defined(Q_OS_ANDROID)
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#elif defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(Q_OS_MACOS) || defined(Q_OS_IOS)
#include <pthread.h>
#include <pthread/qos.h>
#endif

namespace flippad {

void lowerCurrentThreadPriority()
{
#if defined(Q_OS_LINUX) || defined(Q_OS_ANDROID)
    // No Linux cada thread tem o seu id: setpriority com o tid muda só esta thread (aumentar o "nice" não exige privilégio).
    setpriority(PRIO_PROCESS, static_cast<id_t>(::syscall(SYS_gettid)), 10);
#elif defined(Q_OS_WIN)
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#elif defined(Q_OS_MACOS) || defined(Q_OS_IOS)
    pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0);
#endif
}

} // namespace flippad
