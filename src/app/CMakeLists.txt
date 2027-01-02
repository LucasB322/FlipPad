# Núcleo da aplicação (controlador e sessão): biblioteca separada para poder ser testada.
add_library(flippad_appcore STATIC
    EditorSession.h
    EditorController.h EditorController.cpp
    StageController.h StageController.cpp
    ExportController.h ExportController.cpp
    AutosaveController.h AutosaveController.cpp
    UiPreferences.h UiPreferences.cpp
    SliderControl.h SliderControl.cpp
    SelectionController.h SelectionController.cpp SelectionFilters.cpp SelectionPlacement.cpp SelectionEffects.cpp
    EffectCatalog.h EffectCatalog.cpp
    BrushController.h BrushController.cpp
    ColorWheelItem.h ColorWheelItem.cpp
    TimelineController.h TimelineController.cpp TimelineGestures.cpp
    GesturePreferences.h GesturePreferences.cpp
    Keymap.h Keymap.cpp
    FontLibrary.h FontLibrary.cpp
    TextController.h TextController.cpp
    ImportController.h ImportController.cpp
    AudioBackend.h AudioPlatform.cpp
    AudioController.h AudioController.cpp
    OwnAudioDecoder.h OwnAudioDecoder.cpp
    AudioLibrary.h AudioLibrary.cpp
    MediaLayerController.h MediaLayerController.cpp
    BrushTipSync.h BrushTipSync.cpp
    BrushStudio.cpp
    MediaBackendChoice.h MediaBackendChoice.cpp
    WaveformItem.h WaveformItem.cpp
    AtelierItems.h AtelierItems.cpp
    CraftItems.h CraftItems.cpp
    IconTable.h IconTable.cpp
    AppShell.h AppShell.cpp
    StartupLog.h StartupLog.cpp
    SplashSceneItem.h SplashSceneItem.cpp
    WorkspaceLayout.h WorkspaceLayout.cpp
    IncubationDriver.h IncubationDriver.cpp
    SelfTest.h SelfTest.cpp
    QmlTypes.h QmlTypes.cpp)
flippad_set_warnings(flippad_appcore)
# Mega Update, Parte 3: a versão (Ajustes > Sobre) e o inventário de licenças dentro do aplicativo
target_compile_definitions(flippad_appcore PRIVATE FLIPPAD_VERSION="${PROJECT_VERSION}")
qt_add_resources(flippad_appcore "flippad_docs"
    PREFIX "/docs"
    BASE "${PROJECT_SOURCE_DIR}/docs"
    FILES "${PROJECT_SOURCE_DIR}/docs/LICENCAS.md")
target_include_directories(flippad_appcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(flippad_appcore PUBLIC
    flippad_domain flippad_drawing flippad_history flippad_animation
    flippad_timeline flippad_persistence flippad_rendering flippad_stage flippad_export flippad_brushes flippad_editing flippad_media
    flippad_brand flippad_library
    Qt6::Qml Qt6::Quick)
# V.3 fase 7: Qt Multimedia (tocar, gravar e decodificar MP3/FLAC/AAC/M4A) é OPCIONAL na compilação. Sem ele o FlipPad importa
# WAV/AIFF e guarda o áudio no projeto, mas não toca nem grava (a interface diz isso). Os pacotes oficiais levam o módulo.
if(TARGET Qt6::Multimedia)
    target_link_libraries(flippad_appcore PUBLIC Qt6::Multimedia)
    target_compile_definitions(flippad_appcore PUBLIC FLIPPAD_HAS_MULTIMEDIA=1)
endif()

# V.3 fase 8: vídeo pelo adaptador FFmpeg, quando ele existe nesta compilação.
if(TARGET flippad_ffmpeg)
    target_link_libraries(flippad_appcore PUBLIC flippad_ffmpeg)
    target_compile_definitions(flippad_appcore PUBLIC FLIPPAD_HAS_FFMPEG=1)
    if(FLIPPAD_PRORES_SOFTWARE)
        target_compile_definitions(flippad_appcore PRIVATE FLIPPAD_PRORES_SOFTWARE=1)
    else()
        target_compile_definitions(flippad_appcore PRIVATE FLIPPAD_PRORES_SOFTWARE=0)
    endif()
endif()

# Executável: só o main() e os recursos QML.
qt_add_executable(flippad main.cpp)
flippad_set_warnings(flippad)
target_link_libraries(flippad PRIVATE flippad_appcore)
target_compile_definitions(flippad PRIVATE FLIPPAD_APP_VERSION="${PROJECT_VERSION}")
# No Windows: aplicativo gráfico (sem janela de console). Sem efeito em Linux/macOS.
set_target_properties(flippad PROPERTIES WIN32_EXECUTABLE TRUE MACOSX_BUNDLE TRUE)
if(WIN32)
    # ícone do executável: o .ico da marca (branding/gerado/windows), com caminho absoluto para o rc.exe achar
    set(FLIPPAD_ICO "${PROJECT_SOURCE_DIR}/branding/gerado/windows/flippad.ico")
    configure_file(flippad.rc.in ${CMAKE_CURRENT_BINARY_DIR}/flippad.rc @ONLY)
    target_sources(flippad PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/flippad.rc)
endif()
if(ANDROID)
    set_target_properties(flippad PROPERTIES QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}" QT_ANDROID_VERSION_CODE 400)
    # V.3 redesign: manifesto próprio só para ligar o ícone da marca (android/res, gerado por flippad_marca)
    set_target_properties(flippad PROPERTIES QT_ANDROID_PACKAGE_SOURCE_DIR "${PROJECT_SOURCE_DIR}/android")
    # o androiddeployqt varre estes QML para empacotar os módulos usados (QtQuick.Shapes, Layouts, Window)
    set_property(TARGET flippad PROPERTY QT_QML_ROOT_PATH "${PROJECT_SOURCE_DIR}/qml")
endif()
if(IOS)
    qt_import_qml_plugins(flippad) # Qt estático no iOS: liga os plugins QML usados pela interface
    set_target_properties(flippad PROPERTIES
        MACOSX_BUNDLE_GUI_IDENTIFIER "app.flippad.FlipPad"
        MACOSX_BUNDLE_BUNDLE_NAME "FlipPad"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "400"
        XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon")
    # ícone da marca: catálogo de recursos gerado por flippad_marca (ios/Assets.xcassets)
    target_sources(flippad PRIVATE "${PROJECT_SOURCE_DIR}/ios/Assets.xcassets")
    set_source_files_properties("${PROJECT_SOURCE_DIR}/ios/Assets.xcassets" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()

file(GLOB FLIPPAD_QML_FILES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/qml/*.qml)
qt_add_resources(flippad "qml"
    PREFIX "/qml"
    BASE "${PROJECT_SOURCE_DIR}/qml"
    FILES ${FLIPPAD_QML_FILES})
