# Política de compatibilidade dos projetos

| Arquivo | Versões do conteúdo | Abre na V.3? | Ao salvar |
|---|---|---|---|
| `.flippad.json` (V.1/V.2 e fases iniciais da V.3) | v1 a v5 (JSON) | Sim, migrado automaticamente na memória | Cria `Nome.flipad` ao lado; o `.flippad.json` **não é alterado nem apagado** |
| `.flipad` (V.3) | v5 (JSON) | Sim | Sobrescreve com gravação atômica e guarda a versão anterior em `.bak` |

Regras:
1. **Ler sempre o antigo.** Toda versão nova abre todos os formatos anteriores. As fixtures v1–v4 ficam congeladas em
   `tests/data` e o teste `tst_compat` falha se o resultado mudar.
2. **Nunca reescrever o arquivo do usuário num formato diferente sem deixar o original.** A migração gera um arquivo
   novo.
3. **Arquivo mais novo que o app:** se o `version` for maior que o que o app conhece, ele recusa abrir e avisa (não
   tenta adivinhar e não salva por cima).
4. **Arquivo danificado:** o app abre a cópia `.bak` e avisa.
5. **Próxima mudança prevista:** o conteúdo do `.flipad` deve passar a ser um recipiente SQLite (ADR-3 em
   `docs/v3/02-arquitetura.md`). Quando acontecer, `.flipad` em JSON continuará abrindo (o app reconhece pelo início do
   arquivo) e a conversão seguirá a regra 2.
6. O histórico de desfazer não faz parte do projeto.
7. **Teatro:** favoritos, datas e miniaturas ficam em `.teatro/` dentro da pasta de projetos, nunca dentro do projeto.
   O Teatro não reescreve nem migra projetos: renomear, mover e duplicar mexem no arquivo inteiro; excluir move o
   arquivo (e o `.bak`) para `.teatro/lixeira/`. Apagar a pasta `.teatro` só perde favoritos e miniaturas (refeitas).
