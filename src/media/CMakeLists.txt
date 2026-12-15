# Importação de materiais (V.3 fase 7): reconhecer e validar arquivos pelo conteúdo, decodificar imagens e GIFs com
# limites de memória, áudio (WAV/AIFF/MP3 próprios, forma de onda, mixagem e sincronia) e licença de fontes. Só QtCore/QtGui:
# nada de Qt Quick nem de Qt Multimedia (o decodificador da plataforma fica na camada app).
add_library(flippad_media STATIC
    FileProbe.h FileProbe.cpp
    ImageImport.h ImageImport.cpp
    TgaDecoder.h TgaDecoder.cpp
    GifImport.h GifImport.cpp
    AudioCodec.h AudioCodec.cpp
    Mp3Decoder.cpp
    AudioMixer.h AudioMixer.cpp
    SoundSynth.h SoundSynth.cpp
    FontFile.h FontFile.cpp)
flippad_set_warnings(flippad_media)
target_include_directories(flippad_media PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
# MP3 próprio (minimp3, CC0): SYSTEM para os avisos do código de terceiros não se misturarem aos nossos
target_include_directories(flippad_media SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/minimp3)
target_link_libraries(flippad_media PUBLIC flippad_domain Qt6::Gui)
