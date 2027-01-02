#pragma once

namespace flippad {

class AnimationDocument;

// Mega Update, Parte 2: as pontas de imagem do usuário viajam DENTRO do projeto.
//  - registerProjectTips: ao abrir, as pontas guardadas no projeto ficam disponíveis para desenhar;
//  - syncProjectTips: antes de gravar, cada ponta do usuário que algum traço usa é copiada para o projeto (sem
//    nenhuma ponta do usuário registrada, não procura nada).
void registerProjectTips(const AnimationDocument& document);
void syncProjectTips(AnimationDocument& document);

} // namespace flippad
