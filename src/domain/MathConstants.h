#pragma once

namespace flippad {

// π do projeto. Sem M_PI (o MSVC não define) e sem std::numbers: o <numbers> não existe na libc++ do NDK 25
// (Android) nem é lido pelo moc do Qt 6.4. O teste tst_architecture::noUnportableMathConstants impede a volta.
inline constexpr double kPi = 3.14159265358979323846;

} // namespace flippad
