# Política de compatibilidade dos projetos

| Arquivo | Versões do conteúdo | Abre na 4.0? | Ao salvar |
|---|---|---|---|
| `.flippad.json` (V.1/V.2 e fases iniciais da V.3) | v1 a v5 (JSON) | Sim, migrado automaticamente na memória | Cria `Nome.flipad` ao lado; o `.flippad.json` **não é alterado nem apagado** |
| `.flipad` (V.3) | v5 (JSON) | Sim | Grava no v6 e guarda o original em `<arquivo>.v5` (e a versão anterior em `.bak`) |
| `.flipad` (4.0, Mega Update) | v6 (recipiente: JSON + arquivos originais conferidos por SHA-1) | Sim | Sobrescreve com gravação atômica e guarda a versão anterior em `.bak` |

Regras:
1. **Ler sempre o antigo.** Toda versão nova abre todos os formatos anteriores. As fixtures v1–v6 ficam congeladas em
   `tests/data` (SHA-256 conferido) e o teste `tst_compat` falha se o resultado mudar. A do v6
   (`tests/data/v6/mega-update.flipad`) tem tudo do Mega Update: pincéis v3, pontas, linha viva, efeitos com chaves,
   camadas de imagem e de vídeo e áudio em faixas; o teste confere também que o gravador v6 não mudou de forma.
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
