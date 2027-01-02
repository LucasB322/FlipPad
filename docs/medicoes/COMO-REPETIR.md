# Como repetir as medições e as auditorias

## Medições (Release; a primeira linha de cada saída identifica CPU, núcleos, Qt e tipo de build)
```
cmake -S . -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release -DFLIPPAD_BUILD_TESTS=ON -DFLIPPAD_BUILD_TOOLS=OFF
cmake --build build-rel --target bench_stress bench_ui
cd build-rel
export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software     # num aparelho/GPU reais: NÃO defina estas variáveis

# motor (sem interface)
./tests/bench_stress --frames 100                # ou 500, 1000: reprodução, saltos, miniaturas, histórico, E/S (foto, gravar, abrir)
./tests/bench_stress --frames 1 --history        # memória do histórico (3000 traços, desfazer 500)
./tests/bench_stress --frames 100 --strokes 400 --skip-io    # desenho complexo
./tests/bench_stress --frames 100 --layers 16 --skip-io      # 20 camadas
./tests/bench_stress --frames 120 --strokes 150 --playback-sim 24 [--prefetch]   # reprodução fria, custo do tick na interface
./tests/bench_stress --frames 48 --export-probe  # V.3 fase 8: prévia, GIF, sequência, H.264/HEVC/ProRes + AAC, 4K e pico de memória
# Mega Update: vídeo como camada (1080p H.264, 10 s, 30 fps; um com quadro-chave a cada 1 s e outro a cada 10 s)
ffmpeg -f lavfi -i testsrc2=s=1920x1080:r=30:d=10 -c:v libx264 -preset veryfast -crf 23 -g 30 -pix_fmt yuv420p /tmp/gop30.mp4
ffmpeg -f lavfi -i testsrc2=s=1920x1080:r=30:d=10 -c:v libx264 -preset veryfast -crf 23 -g 300 -pix_fmt yuv420p /tmp/gop300.mp4
./tests/bench_stress --video-probe /tmp/gop30.mp4 && ./tests/bench_stress --video-probe /tmp/gop300.mp4
# Mega Update, Parte 2 (Release): efeitos e linha viva; custo de cada pincel da biblioteca
./tests/bench_stress --vfx-probe > ../docs/medicoes/v4-p2-vfx-probe.txt
./tests/bench_stress --brush-probe > ../docs/medicoes/v4-p2-brush-probe.txt
# Mega Update, Parte 3 (Release, com -DFLIPPAD_BUILD_TOOLS=ON): a abertura e o teste de produção
./tools/flippad_marca --medir-aberturas && ./tests/tst_production

# interface completa (QML + cena gráfica): latência caneta -> imagem e FPS de reprodução
./tests/bench_ui --frames 100 --strokes 20 --fps 12,24,30 --samples 240
./tests/bench_ui --frames 100 --strokes 90 --fps 24,30 [--prefetch | --no-prefetch]
```
Meça antes e depois no mesmo equipamento e sem outros programas pesados rodando (há variação de ±1 fps entre execuções).
Orçamento do cache de rasters: `FLIPPAD_CACHE_MB=128`. Pré-carga: `FLIPPAD_PREFETCH=0` ou `1` (padrão: liga com 2+ núcleos).

## Auditorias com sanitizers (Debug, GCC)
```
# AddressSanitizer + UndefinedBehaviorSanitizer + LeakSanitizer
cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DFLIPPAD_BUILD_TOOLS=OFF \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined -g -O1" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined" -DCMAKE_SHARED_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build-asan && cd build-asan
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ASAN_OPTIONS=detect_leaks=1:detect_stack_use_after_return=1 LSAN_OPTIONS=suppressions=$PWD/../tests/lsan.supp \
  UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 ctest --timeout 250

# ThreadSanitizer (o Qt do sistema não é instrumentado: ignore os acessos feitos por bibliotecas sem instrumentação)
cmake -S . -B build-tsan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DFLIPPAD_BUILD_TOOLS=OFF \
  -DCMAKE_CXX_FLAGS="-fsanitize=thread -fno-omit-frame-pointer -g -O1" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread" -DCMAKE_SHARED_LINKER_FLAGS="-fsanitize=thread"
cmake --build build-tsan --target tst_content tst_cache tst_prefetch tst_drawing tst_rendering tst_editor tst_stress \
  tst_exportpipeline tst_exportwindow && cd build-tsan     # (tst_exportfiles não: o TSan falha ao criar processos)
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software TSAN_OPTIONS="halt_on_error=0 ignore_noninstrumented_modules=1" ./tests/tst_prefetch
```

## Injeção de defeitos (V.3 fase 8)
Aplique um defeito, recompile, rode o teste e restaure o arquivo **com data nova** (`touch`/regravar): restaurar com a data
antiga faz o Ninja manter o objeto com defeito e contamina as rodadas seguintes. Antes de começar, confira que a base passa.
