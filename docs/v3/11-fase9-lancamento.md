# FlipPad 3D V.3 · Fase 9 — integração, qualidade e lançamento

**Veredito: a V.3 NÃO é candidata ao lançamento ainda.** No Linux (x86-64) ela compila, passa em todos os testes e
não tem perda de projeto conhecida. Os critérios de candidata exigem mais do que isso, e quatro pontos continuam
abertos, todos sem evidência a favor (seção 7): Windows, Android e iOS sem compilação+teste confirmados desde a
última correção; licença do próprio FlipPad indefinida; recipiente `.flipad` em SQLite (ADR-3) não implementado;
teste em aparelho real (caneta, toque, áudio) nunca feito. Nada foi publicado.

Ambiente de todas as medições e testes: Ubuntu 24.04, GCC 13.3, Qt 6.4.2, FFmpeg 6.1.1, Xeon de 2 núcleos, 8 GB,
plataforma `offscreen` com rasterização por software (sem GPU, sem caneta, sem tela de toque, sem alto-falante).

## 1. Auditoria (Stage/Backstage, desenho, pincéis, timeline, camadas, onion, seleção, filtros, gestos, importação, texto, áudio, exportação)

Como foi feita: leitura dos 10 relatórios de fase contra o plano (`03-plano-de-fases.md`), busca de código
incompleto (nenhum `TODO`/`FIXME` no código), revisão dos fluxos que atravessam módulos (abrir/salvar, trocar de
projeto, fechar o app) e um teste novo que aplica **cada ferramenta** a um projeto com 4 quadros × 4 camadas todos
preenchidos e confere célula por célula o que mudou (`tst_integrity`).

| Achado | Gravidade | Situação |
|---|---|---|
| **Novo/Abrir descartavam alterações não salvas**, sem aviso; fechar o app também | Perda de dados | **Corrigido** (`AutosaveController`): antes de trocar de projeto o atual é salvo; se a gravação falhar, a troca é cancelada (nada é descartado) |
| **Não havia salvamento automático** | Perda de dados em queda/fechamento à força | **Corrigido**: salva 45 s depois da última alteração, ao ir para segundo plano (Android/iOS) e ao sair; nunca no meio de um traço, da reprodução ou de outra gravação (adia 2 s) |
| **Formato `.flipad` do plano (ADR-3: recipiente SQLite, F2) nunca foi implementado**; o app gravava `.flippad.json` | Desvio do plano | **Parcial**: extensão oficial passa a ser `.flipad` (conteúdo: JSON v5, o mesmo de antes). Projetos `.flippad.json` abrem; ao salvar vira um `.flipad` ao lado e **o original não é tocado**. O recipiente SQLite continua **pendente** |
| Barra da timeline com ~25 botões (7 só de vista) e rolagem horizontal em tablet | Interface | **Corrigido**: zoom, ajustar, centralizar e altura das linhas ficaram num painel "Vista da timeline" (1 botão); a barra cabe inteira em 1180 px |
| Histórico de desfazer não é salvo no projeto | Limitação | Documentada (é por sessão, como no Flipnote) |
| Nenhuma ferramenta alterou outro quadro/camada | — | **Verificado** (pincel, borracha, mistura, balde, limpar, transformar, filtro na seleção, texto, imagem importada; camada travada nunca muda) |

Nas demais áreas a auditoria não achou função incompleta além das limitações já declaradas em cada fase (ex.: sem
duração independente por camada, sem keyframes — fora do escopo flipbook).

## 2. Testes executados (resultados reais)

| Suíte | Resultado |
|---|---|
| `ctest` Debug (35 suítes, inclui `tst_integrity` nova com 18 casos e `tst_ui` com 77) | **35/35 passaram** |
| `ctest` com AddressSanitizer + UBSan + LeakSanitizer | **35/35 passaram** |
| Injeção de falhas no `tst_integrity` (4 defeitos plantados: sem proteção ao trocar de projeto, sem cópia de segurança, salvar no meio do traço, "limpar" na camada errada) | **4/4 detectados** |
| `flippad --self-test` (autoteste da interface real) | ver seção 8 |
| Projetos de exemplo (`examples/*.flipad`) abrem | teste `theBundledExampleProjectsOpen` |

Medições (Release, todas em `docs/medicoes/v3-fase9-projetos.txt`, com os comandos para repetir):

| Cenário | Resultado medido |
|---|---|
| Pequeno: 24 quadros × 4 camadas | reprodução p50 2,51 ms/quadro; salvar 1 ms; abrir 1 ms |
| Grande: **3000 quadros × 12 camadas**, 20 traços/quadro | memória +212,7 MiB (vetores) e +474,8 MiB com o cache de 256 MiB cheio; reprodução fria p50 8,42 / p95 11,16 / máx 25,63 ms; saltos aleatórios com onion p50 15,88 ms; reprodução simulada a 24 fps: **0 de 120 quadros fora do prazo**; salvar 350 ms (fora da interface, arquivo 88,1 MiB); abrir 762 ms (+6,8 ms na interface) |
| Traço (custo do motor, **não** é latência de tela) de 960×540 a 4096×4096 | movimento p50 0,01 ms; tocar ≤ 1,24 ms (máx); soltar ≤ 2,62 ms (máx) |
| Histórico: 3000 traços numa célula | +56,1 MiB |
| Exportação 240 quadros 1080p + WAV 10 s | GIF 854×480 3,27 s; sequência PNG 8,37 s; H.264+AAC 3,88 s (+354 MiB); HEVC 8,26 s; ProRes 4444 40,42 s; H.264 4K 14,69 s (+904 MiB) |
| Importação | JPEG 4000×3000: 59 ms; GIF de 240 quadros: 59 ms (70,3 MB de pixels); WAV 3 min: 54 ms; projeto com esse áudio: salvar 89 ms, abrir 288 ms |
| Projetos antigos | fixtures congeladas v1–v4 abrem idênticas (`tst_compat`); `.flippad.json` abre e salva como `.flipad` sem tocar o original |

Observações honestas: com 3000 quadros × 12 camadas o cache de 256 MiB não comporta tudo e a 2ª passada
re-renderiza (p50 igual à fria, 8,50 ms) — dentro do prazo de 24 fps (41,7 ms), mas em aparelho fraco isso não foi
medido. A exportação 4K usa +904 MiB: em celulares com pouca memória pode falhar (lá o FFmpeg está desligado, ver 3).

## 3. Compatibilidade por plataforma (só o que tem evidência)

| Plataforma | Compila | Testes | Caneta/gestos/atalhos | Renderização | Áudio | Armazenamento | Distribuição |
|---|---|---|---|---|---|---|---|
| **Linux x86-64** | **Sim** (aqui e no GitHub `ci`) | **Sim**, todos | Gestos e caneta só **simulados** (eventos Qt sintéticos); atalhos testados | software/offscreen e Xvfb+Mesa | decodificação e mixagem testadas; **sem alto-falante real** | testado (gravação atômica, cópia de segurança) | AppImage: gerado e autoteste aprovado em Ubuntu 22.04/24.04 limpos (fase anterior) |
| **Windows** | **Desconhecido** após o commit e4faec9 (a execução anterior falhou) | Não confirmado | Não testado | Não testado | Não testado | Renomeação atômica com `MoveFileExW` — só compilada aqui por leitura, **não executada** | `.exe` portátil sem assinatura (SmartScreen avisa) |
| **Android** | **Desconhecido** após e4faec9 | Não | Não | Não | Não | Não | APK assinado só se os segredos da chave existirem; **sem exportação de vídeo** (FFmpeg desligado) |
| **iOS** | Não (exige macOS + conta Apple) | Não | Não | Não | Não | Não | Não gerado |

**Não declaro compatibilidade com Windows, Android nem iOS.** Para obter a evidência: rodar os workflows `Windows
(testes)`, `Pacotes` e `iOS` no GitHub e colar os erros (o job "diagnóstico" do `Pacotes` abre uma Issue com o log).

## 4. Experiência de uso

Capturas reais em três tamanhos (celular 390×844, tablet 1180×820, computador 1920×1080). Mudança feita: os 7 botões
de vista da timeline viraram um painel; em tablet a barra deixou de rolar. Mantido sem mudança (decisão): a barra
superior do computador com 8 ícones (novo, abrir, salvar, grade, onion, exportar, ajustes, camadas) — no celular a
grade e o onion já vão para Ajustes. Não testado: telas reais, leitor de tela, uso por crianças/iniciantes.

## 5. Integridade de dados

- Gravação atômica (arquivo temporário + renomeação) e cópia de segurança `.bak` da versão anterior; arquivo
  danificado abre a cópia e avisa (teste com arquivo cortado ao meio).
- Exportação interrompida/cancelada não deixa arquivo pela metade com o nome final (finalização atômica da fase 8).
- Salvamento automático e proteção ao trocar de projeto (seção 1).
- Migração: v1→v5 automática ao abrir; `.flippad.json` → `.flipad` sem apagar o antigo. Política em
  `docs/COMPATIBILIDADE-DE-PROJETOS.md`.

## 6. Distribuição

Feito nesta fase: `CHANGELOG.md` (lista da V.3), `docs/GUIA-DE-USO.md` (uso + 4 tutoriais iniciais),
`examples/` (4 projetos `.flipad`), `docs/COMPATIBILIDADE-DE-PROJETOS.md`, `docs/LICENCAS.md` (inventário).
Pacotes e assinatura: `docs/DISTRIBUICAO.md` (inalterado no procedimento).

**Bloqueios de licença encontrados** (detalhes em `docs/LICENCAS.md`; não é parecer jurídico):
1. O FlipPad **não tem licença** (não há `LICENSE`). Sem ela ninguém pode redistribuir legalmente.
2. O AppImage Linux leva o FFmpeg do Ubuntu **ligado a libx264/libx265 (GPL)**: o pacote como um todo passa a ter
   obrigações GPL (código-fonte e licença compatível). Ou o FlipPad adota GPL, ou o AppImage precisa de um FFmpeg
   LGPL sem x264/x265 (como já é feito no Windows).
3. Os nomes "FlipPad" e a identidade "Flipnote" precisam de verificação de marca antes de publicar.

## 7. Critérios de candidata ao lançamento

| Critério | Situação | Evidência |
|---|---|---|
| Recursos essenciais implementados | **Quase**: falta o recipiente SQLite do `.flipad` (ADR-3) | seção 1 |
| Compila nas plataformas previstas | **Só Linux comprovado** | seção 3 |
| Testes críticos passam | **Linux: sim** | seção 8 |
| Sem perda de projeto conhecida | **Sim, no Linux** (2 riscos corrigidos nesta fase) | `tst_integrity` + injeção 4/4 |
| Exportação produz arquivos válidos | **Linux: sim** (validados com ffprobe/mediainfo na fase 8) | `tst_exportfiles` |
| Interface consistente entre plataformas | **Não verificado** fora do Linux | — |
| Limitações documentadas | **Sim** | este documento e os relatórios de fase |

## 8. Resultados desta entrega

Executado em 2026-12-07, Linux x86-64 (ambiente do topo):

- `ctest` Debug: **35/35 suítes passaram** (55 s). `tst_integrity` 18/18, `tst_ui` 77/77.
- `ctest` com AddressSanitizer + UBSan + LeakSanitizer: **35/35 passaram**, sem erro de memória nem vazamento.
- Compilação limpa a partir do zip entregue: compilou sem erro, `ctest` **35/35**, `flippad --self-test` **APROVADO**.
- **Não executado**: ThreadSanitizer completo (o `tst_exportfiles` não roda sob TSan por causa do `fork`), qualquer
  teste em Windows, Android, iOS ou aparelho físico.

## 9. Construir a versão de distribuição

```
# Linux (AppImage; precisa de Ubuntu 22.04 para a glibc mais antiga suportada)
scripts/build-appimage.sh            # gera FlipPad-x86_64.AppImage e roda o autoteste
# Windows (PowerShell, MSVC 2022 + Qt 6.5): scripts/build-windows.ps1  → .exe portátil (NSIS)
# Android/Windows/Linux de uma vez: GitHub → Actions → Pacotes → Run workflow (ou git tag vX.Y.Z && git push --tags)
# iOS: workflow "iOS" depois de cadastrar os segredos da Apple (lista no topo de ios.yml)
# Verificação local antes de qualquer pacote:
cmake -S . -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build-rel
cd build-rel && QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ctest --output-on-failure
./flippad --self-test captura.png
```

Antes de publicar: definir a licença (bloqueio 1), resolver o FFmpeg GPL do AppImage (bloqueio 2), rodar os
workflows de Windows/Android e repetir o teste de aceitação de `docs/DISTRIBUICAO.md` em cada pacote.
