#pragma once
#include <functional>
#include <memory>

#include "app/AudioBackend.h"

namespace flippad::papercraft {

// O microfone, sem pedir nada à pessoa antes da hora.
//
// No Android, perguntar ao Qt 6.5 "há microfone?" não é só uma pergunta: ele testa os formatos de gravação e, para isso,
// PEDE A PERMISSÃO de gravar e segura a interface até a resposta. A Área de Áudio pergunta ao ser criada, ou seja, durante
// a abertura. O pedido aparecia antes de o ateliê existir e, quando terminava sem resposta (como no emulador, onde não há
// quem toque na tela), o Qt derrubava o aplicativo: sinal 11 no endereço 0x28, de QFuture::result() num pedido vazio.
//
// Aqui `exists` diz se há microfone sem abri-lo e sem pedir nada. A permissão fica para quando a pessoa toca em Gravar:
// o AudioInput::start da plataforma já a pede sem segurar a interface.
std::unique_ptr<AudioInput> quietMicrophone(std::unique_ptr<AudioInput> real, std::function<bool()> exists);

// As peças de áudio da plataforma, com o microfone discreto no Android. Nos outros sistemas, exatamente as do projeto.
AudioBackend createAudioBackend();

} // namespace flippad::papercraft
