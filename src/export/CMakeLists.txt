# Exportação: renderização fora da tela sobre um instantâneo imutável do projeto. Só o Stage entra na imagem final.
# V.3 fase 8: pipeline completo (plano One Shot/Ping Pong, filtros de saída, GIF próprio, imagens, áudio, validação e
# finalização atômica). Vídeo passa pela porta MediaBackend; a implementação com FFmpeg fica no módulo "ffmpeg".
add_library(flippad_export STATIC
    FrameExporter.h FrameExporter.cpp
    ExportSettings.h ExportSettings.cpp
    ExportPlan.h ExportPlan.cpp
    ImageEncoders.h ImageEncoders.cpp
    GifEncoder.h GifEncoder.cpp
    MediaBackend.h MediaBackend.cpp
    ExportPipeline.h ExportPipeline.cpp)
flippad_set_warnings(flippad_export)
target_include_directories(flippad_export PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(flippad_export PUBLIC flippad_drawing flippad_media)
