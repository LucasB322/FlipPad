# O que cada sistema pede do executável: as mesmas configurações do projeto atual (src/app/CMakeLists.txt), com nome
# próprio onde o sistema usa o nome para distinguir aplicativos (as duas versões podem ficar instaladas lado a lado).
if(WIN32)
    set(FLIPPAD_ICO "${FLIPPAD_ROOT}/branding/gerado/windows/flippad.ico") # o ícone da marca, sem mudança
    configure_file("${FLIPPAD_ROOT}/src/app/flippad.rc.in" "${CMAKE_CURRENT_BINARY_DIR}/papercraft.rc" @ONLY)
    target_sources(flippad_papercraft PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/papercraft.rc")
endif()

# Antes da primeira publicação, escolha um identificador seu (ex.: -DPAPERCRAFT_APP_ID=br.com.seunome.flippad): para o Android e
# para a Apple ele é a identidade do aplicativo, e trocar depois cria outro aplicativo, sem os projetos do anterior.
set(PAPERCRAFT_APP_ID "" CACHE STRING "Identificador do aplicativo no Android e no iOS (vazio: o de desenvolvimento)")
# Precisa aumentar a cada pacote publicado (Android: versionCode; iOS: CFBundleVersion).
set(PAPERCRAFT_BUILD_NUMBER 420 CACHE STRING "Número interno da versão")

if(ANDROID)
    set_target_properties(flippad_papercraft PROPERTIES
        QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
        QT_ANDROID_VERSION_CODE ${PAPERCRAFT_BUILD_NUMBER})
    # o manifesto é da PaperCraft (outro nome de pacote); os ícones da marca vêm da pasta android/ do projeto
    set(_package_dir "${CMAKE_CURRENT_BINARY_DIR}/android-papercraft")
    file(REMOVE_RECURSE "${_package_dir}")
    file(COPY "${FLIPPAD_ROOT}/android/res" DESTINATION "${_package_dir}")
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/android/AndroidManifest.xml" "${_package_dir}/AndroidManifest.xml" COPYONLY)
    if(PAPERCRAFT_APP_ID)
        file(READ "${_package_dir}/AndroidManifest.xml" _manifest)
        string(REPLACE "package=\"org.qtproject.example.flippad_papercraft\"" "package=\"${PAPERCRAFT_APP_ID}\"" _manifest "${_manifest}")
        file(WRITE "${_package_dir}/AndroidManifest.xml" "${_manifest}")
    endif()
    set_target_properties(flippad_papercraft PROPERTIES QT_ANDROID_PACKAGE_SOURCE_DIR "${_package_dir}")
    # o androiddeployqt varre estes QML para empacotar os módulos usados (QtQuick.Shapes, Layouts, Dialogs...)
    set_property(TARGET flippad_papercraft PROPERTY QT_QML_ROOT_PATH "${CMAKE_CURRENT_BINARY_DIR}/qml")
endif()

if(IOS)
    qt_import_qml_plugins(flippad_papercraft) # Qt estático no iOS: liga os plugins QML usados pela interface
    set(_bundle_id "app.flippad.FlipPad.PaperCraft")
    if(PAPERCRAFT_APP_ID)
        set(_bundle_id "${PAPERCRAFT_APP_ID}")
    endif()
    set_target_properties(flippad_papercraft PROPERTIES
        MACOSX_BUNDLE_GUI_IDENTIFIER "${_bundle_id}"
        MACOSX_BUNDLE_BUNDLE_NAME "FlipPad"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PAPERCRAFT_BUILD_NUMBER}"
        XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon")
    target_sources(flippad_papercraft PRIVATE "${FLIPPAD_ROOT}/ios/Assets.xcassets")
    set_source_files_properties("${FLIPPAD_ROOT}/ios/Assets.xcassets" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()
