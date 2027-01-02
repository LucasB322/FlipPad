# Política de compatibilidade dos projetos

| Arquivo | Versões do conteúdo | Abre hoje? | Ao salvar |
|---|---|---|---|
| `.flippad.json` (V.1/V.2 e fases iniciais da V.3) | v1 a v5 (JSON) | Sim, migrado automaticamente na memória | Cria `Nome.flipad` ao lado; o `.flippad.json` **não é alterado nem apagado** |
| `.flipad` (V.3) | v5 (JSON) | Sim | Grava no v6 e guarda o original em `<arquivo>.v5` (e a versão anterior em `.bak`) |
| `.flipad` (4.0, Mega Update) | v6 (recipiente: JSON + arquivos originais conferidos por SHA-1) | Sim | Sobrescreve com gravação atômica e guarda a versão anterior em `.bak` |
| `.flipad` com pincéis Papercraft (30/12/2026) | v7: o v6 mais o campo `material` nos traços de papel | Sim | Igual ao v6 |

**O v7 só é usado quando o projeto tem peças de papel.** Sem elas, o arquivo continua v6 e abre nas versões anteriores. Com
elas, uma versão anterior a 30/12/2026 recusa o projeto com a mensagem da regra 3, sem mexer no arquivo. Um projeto v6 passa
a v7 na gravação seguinte ao primeiro traço de papel; a última gravação em v6 fica no `.bak` até a próxima.

Regras:
1. **Ler sempre o antigo.** Toda versão nova abre todos os formatos anteriores. As fixtures v1–v7 ficam congeladas em
   `tests/data` (SHA-256 conferido) e o teste `tst_compat` falha se o resultado mudar. A do v6
   (`tests/data/v6/mega-update.flipad`) tem tudo do Mega Update: pincéis v3, pontas, linha viva, efeitos com chaves,
   camadas de imagem e de vídeo e áudio em faixas; a do v7 (`tests/data/v7/papercraft.flipad`), os 16 materiais. O teste
   confere também que os gravadores não mudaram de forma.
2. **Nunca reescrever o arquivo do usuário num formato diferente sem deixar o original.** A migração gera um arquivo
   novo.
3. **Arquivo mais novo que o app:** se o `version` for maior que o que o app conhece, ele recusa abrir e avisa (não
   tenta adivinhar e não salva por cima).
4. **Arquivo danificado:** o app abre a cópia `.bak` e avisa.
5. **Recipiente:** no Mega Update o `.flipad` virou um recipiente próprio (JSON + blocos conferidos por SHA-1), no lugar
   do SQLite previsto no ADR-3. `.flipad` em JSON continua abrindo (o app reconhece pelo início do arquivo) e a conversão
   segue a regra 2.
6. O histórico de desfazer não faz parte do projeto.
7. **Teatro:** favoritos, datas e miniaturas ficam em `.teatro/` dentro da pasta de projetos, nunca dentro do projeto.
   O Teatro não reescreve nem migra projetos: renomear, mover e duplicar mexem no arquivo inteiro; excluir move o
   arquivo para `.teatro/lixeira/`, de onde ele pode ser restaurado ou apagado de vez (sempre com confirmação). Apagar a pasta `.teatro` só perde favoritos e miniaturas (refeitas).
