#include "domain/SimdState.h"

// x86 no computador (Linux, Windows com MinGW, macOS Intel). O Android x86 só existe no emulador: fica de fora (o
// __builtin_cpu_supports dependeria das rotinas de CPU do compilador no NDK, sem ganho que importe ali).
#if (defined(__x86_64__) || defined(__i386__)) && (defined(__GNUC__) || defined(__clang__)) && !defined(__ANDROID__)
#include <immintrin.h>
#define FLIPPAD_SIMD_RESET 1
#endif

namespace flippad {

#ifdef FLIPPAD_SIMD_RESET
namespace {
__attribute__((target("avx"))) void zeroUpper() { _mm256_zeroupper(); }
const bool kHasAvx = __builtin_cpu_supports("avx");
} // namespace

void resetSimdState()
{
    if (kHasAvx)
        zeroUpper();
}
#else
void resetSimdState() {} // ARM (Android, iOS, Apple Silicon), Android x86 e MSVC: nada a fazer aqui
#endif

} // namespace flippad
