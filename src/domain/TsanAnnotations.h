#pragma once
// Anotações para o ThreadSanitizer (só existem em compilações com -fsanitize=thread; nas demais não geram nada).
// A passagem de trabalho entre threads usa o QThreadPool e o QFuture do Qt, cuja sincronização interna o TSan não
// enxerga quando o Qt do sistema não é instrumentado: sem estas marcas ele acusa "corridas" que não existem (o que foi
// escrito antes de entregar a tarefa é, sim, visto por quem a executa). RELEASE e ACQUIRE usam o mesmo endereço
// como "ficha" e dizem ao TSan: "o que aconteceu antes do RELEASE é visível depois do ACQUIRE".
#if defined(__SANITIZE_THREAD__)
#define FLIPPAD_TSAN 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define FLIPPAD_TSAN 1
#endif
#endif

#ifdef FLIPPAD_TSAN
extern "C" void __tsan_acquire(void* addr);
extern "C" void __tsan_release(void* addr);
#define FLIPPAD_TSAN_RELEASE(p) __tsan_release(const_cast<void*>(static_cast<const void*>(p)))
#define FLIPPAD_TSAN_ACQUIRE(p) __tsan_acquire(const_cast<void*>(static_cast<const void*>(p)))
#else
#define FLIPPAD_TSAN_RELEASE(p) ((void)0)
#define FLIPPAD_TSAN_ACQUIRE(p) ((void)0)
#endif
