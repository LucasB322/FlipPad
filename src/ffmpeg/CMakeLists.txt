# Adaptador FFmpeg (V.3 fase 8): o único módulo que inclui cabeçalhos da libav*. Implementa a porta MediaBackend do
# módulo "export" (vídeo MP4/MOV com H.264, HEVC e ProRes; áudio AAC e PCM; releitura para validar; decodificação de
# MP3/FLAC/AAC/M4A para exportar o áudio). Compilado só quando o FFmpeg (>= 5.1) é encontrado pelo pkg-config.
add_library(flippad_ffmpeg STATIC FfmpegBackend.h FfmpegBackend.cpp FfmpegVideo.h FfmpegVideo.cpp)
flippad_set_warnings(flippad_ffmpeg)
target_include_directories(flippad_ffmpeg PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(flippad_ffmpeg PUBLIC flippad_export flippad_drawing PRIVATE PkgConfig::FFMPEG)
