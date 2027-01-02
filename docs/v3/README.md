# FlipPad 3D V.3 · Fase 1 — auditoria e preparação arquitetural

| Documento | Conteúdo |
|---|---|
| [01-diagnostico.md](01-diagnostico.md) | O que foi executado (compilação limpa e testes), inventário, verificação por área, achados F1–F16, medição de canvas |
| [02-arquitetura.md](02-arquitetura.md) | Stage/Backstage, camadas e módulos (reaproveitar/evoluir/criar), regras testadas, ADRs, modelo de dados, formato `.flipad`, migração, riscos de compatibilidade |
| [03-plano-de-fases.md](03-plano-de-fases.md) | Fases F2–F9 com critérios de aceite e as decisões a validar |
| [04-fase2-stage-backstage.md](04-fase2-stage-backstage.md) | **Fase 2 (concluída): Stage, Backstage, divisor, timecode, desfazer/refazer, tela cheia, exportação PNG**, com testes, medições e instruções de compilação |
| [05-fase3-pintura.md](05-fase3-pintura.md) | **Fase 3 (concluída): motor de pintura** — pincéis com formato, pressão, inclinação e estabilização; mistura; borracha com o formato do pincel; biblioteca `.flipbrush`; controles de tamanho/opacidade; disco cromático, paletas, recentes, conta-gotas e soltar cor para preencher; formato v2 |
| [06-fase4-timeline.md](06-fase4-timeline.md) | **Fase 4 (concluída): timeline Flipbook** — régua, playhead, linhas de camadas, exposições, multisseleção, operações em lote com desfazer, espelhar, copiar/colar, mesclagem/duplicar/combinar camadas, onion skin configurável, One Shot/Loop/Ping Pong; formato v3 |
| [10-fase8-exportacao.md](10-fase8-exportacao.md) | **Fase 8 (concluída): exportação avançada** — janela com prévia fiel e miniaturas navegáveis, vídeo MP4/MOV (H.264, HEVC, ProRes) com AAC/PCM pelo adaptador FFmpeg (só encoders que abrem de verdade), One Shot/Ping Pong sem repetir pontas, GIF próprio (2–256 cores, paleta personalizada, limiar de alfa, durações, laço, Floyd-Steinberg e ordenado), imagens PNG/JPG/TIFF/TGA/BMP em 5 resoluções + personalizada, transparência real, pipeline com fila, validação e finalização atômica |
| [12-redesign-teatro-aberturas.md](12-redesign-teatro-aberturas.md) | **Redesign (ateliê), Teatro e aberturas** — marca nova desenhada à mão (ícones das 4 plataformas), interface de ateliê, central de projetos com Criar Novo nos 4 formatos, 5 aberturas com progresso real, mão dominante; testes e pendências |
| [13-correcoes-renderizacao-importacao-interface.md](13-correcoes-renderizacao-importacao-interface.md) | **V.3.1: correções** — causa e correção dos rastros fantasmas (repinte inteiro que virava parcial), MP3 próprio e backend de áudio conferido, imagens importadas de volta ao desenho; interface; testes antes/depois |
| [11-fase9-lancamento.md](11-fase9-lancamento.md) | **Fase 9: integração, qualidade e lançamento** — auditoria, salvamento automático e proteção ao trocar de projeto, extensão `.flipad`, teste "nenhuma ferramenta altera outro quadro/camada", medições de projetos grandes, compatibilidade por plataforma, licenças, critérios de lançamento (**ainda não é candidata**) |
| [09-fase7-importacao-texto-audio.md](09-fase7-importacao-texto-audio.md) | **Fase 7 (concluída): importação, texto e áudio** — menu Adicionar (foto, arquivo, GIF animado, texto, áudio), imagens com transparência na caixa de transformação (quadro ou camada nova em todos os quadros), GIF em quadros com durações preservadas, cancelar e confirmação antes de substituir, ferramenta de texto com fontes do sistema e importadas (licença respeitada), uma faixa de áudio sincronizada com forma de onda, trecho, volume e gravação, formato v5, validação e limites de memória |
| [08-fase6-gestos-flipbook.md](08-fase6-gestos-flipbook.md) | **Fase 6 (concluída): gestos e modo Flipbook** — pan/pinça/rotação com dois dedos, pinça rápida = ajustar, desfazer/refazer por toques configuráveis, rejeição de palma, trackpad; timeline com duplo toque, linhas escaláveis e roláveis, tira de folhear, tocar do início e playhead centralizado; modo Flipbook em tela cheia; atalhos configuráveis; preferências e acessibilidade |
| [07-fase5-selecao-transformacao-filtros.md](07-fase5-selecao-transformacao-filtros.md) | **Fase 5 (concluída): seleção, transformação e filtros** — seleção automática/laço/retângulo/elipse com adicionar/remover/inverter; mover, escala uniforme/livre, rotação, espelhar, pivô, ajuste fino, alinhar e encaixe, em um ou vários quadros, Stage e Backstage, com prévia e 1 passo no histórico; HSB, desfoque gaussiano, ruído, nitidez e lente; cadeia de efeitos não destrutiva por camada; máscaras de recorte/alfa/luminância; formato v4 |

**Estado:** Fases 1 a 8 concluídas; **fase 9 entregue com pendências que impedem o lançamento** (ver 11-fase9-lancamento.md). Fase 1: diagnóstico e plano. Implementado só o essencial: fixtures congeladas do formato v1 + `tst_compat`,
`tst_architecture`, `bench_stress --canvas-probe` e a correção de um aviso do compilador. Nenhuma funcionalidade nova.

Como repetir a verificação:
```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build
cd build && QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ctest --output-on-failure
```
