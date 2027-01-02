# Testes da versão PaperCraft (Qt Test, sem tela: plataforma "offscreen" e Qt Quick em software).
#
#   ctest --test-dir build-papercraft --output-on-failure
#
# Os testes do motor (documento, camadas, pincéis, timeline, projetos, exportação...) são os do projeto atual e continuam
# lá (cmake -S . -B build): a PaperCraft usa o mesmo código, sem cópia. Aqui ficam os que dependem das telas.
set(PAPERCRAFT_TEST_ENV "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;FLIPPAD_SEM_VOZ=1") # (a voz depende do que cada máquina tem)
if(WIN32)
    # Sem tela, o Qt do Windows não procura as fontes do sistema: cada letra vira um quadrado bem mais largo, e os testes
    # mediriam uma interface que ninguém vê. Eles recebem a fonte do próprio Windows. E, sem uma janela de console, o Qt
    # Test manda o resultado para o depurador: as duas últimas variáveis o trazem para a saída normal.
    file(TO_CMAKE_PATH "$ENV{WINDIR}/Fonts" _win_fonts)
    foreach(_font segoeui.ttf segoeuib.ttf)
        if(EXISTS "${_win_fonts}/${_font}")
            configure_file("${_win_fonts}/${_font}" "${CMAKE_CURRENT_BINARY_DIR}/fontes/${_font}" COPYONLY)
        endif()
    endforeach()
    if(EXISTS "${CMAKE_CURRENT_BINARY_DIR}/fontes/segoeui.ttf")
        list(APPEND PAPERCRAFT_TEST_ENV "QT_QPA_FONTDIR=${CMAKE_CURRENT_BINARY_DIR}/fontes")
    else()
        message(STATUS "PaperCraft: não achei a Segoe UI em ${_win_fonts}; os testes que medem textos podem falhar")
    endif()
    list(APPEND PAPERCRAFT_TEST_ENV "QT_ASSUME_STDERR_HAS_CONSOLE=1" "QT_FORCE_STDERR_LOGGING=1")
    # Também sem tela, o seletor de arquivos é o do Qt (com tela, é o do Windows). Ele viria no estilo nativo, que pede o tema
    # de uma janela de verdade e enche o registro de avisos "OpenThemeData() failed". Fusion é o estilo usado no Linux.
    list(APPEND PAPERCRAFT_TEST_ENV "QT_QUICK_CONTROLS_STYLE=Fusion")
endif()

# tst_ui: os MESMOS testes de interface do projeto atual (tests/tst_ui.cpp, compilado sem mudança), rodando com as telas da
# PaperCraft. É a prova de que as telas novas continuam ligadas ao motor: desenhar, camadas, timeline, pincéis, janelas,
# projetos, exportação, atalhos, toque e caneta. A montagem fica desligada (FLIPPAD_SEM_MONTAGEM): estes testes conferem o
# editor pronto; a montagem tem os testes dela em tst_papercraft.
add_executable(tst_ui "${FLIPPAD_ROOT}/tests/tst_ui.cpp")
target_link_libraries(tst_ui PRIVATE papercraft_core Qt6::Test)
target_compile_definitions(tst_ui PRIVATE
    FLIPPAD_QML_DIR="${PROJECT_BINARY_DIR}/qml"
    FLIPPAD_TEST_DATA_DIR="${FLIPPAD_ROOT}/tests/data")
if(MSVC)
    target_compile_options(tst_ui PRIVATE /bigobj) # mais de cem testes num arquivo só: muitas seções no objeto
endif()
# A caneta pelo caminho da plataforma precisa dos cabeçalhos privados do Qt (opcional, como no projeto atual)
set(PAPERCRAFT_QPA_HEADER "")
if(TARGET Qt6::GuiPrivate)
    get_target_property(_gui_private_dirs Qt6::GuiPrivate INTERFACE_INCLUDE_DIRECTORIES)
    foreach(_dir IN LISTS _gui_private_dirs)
        if(NOT _dir MATCHES "\\$<" AND EXISTS "${_dir}/qpa/qwindowsysteminterface.h")
            set(PAPERCRAFT_QPA_HEADER "${_dir}/qpa/qwindowsysteminterface.h")
        endif()
    endforeach()
endif()
if(PAPERCRAFT_QPA_HEADER)
    target_link_libraries(tst_ui PRIVATE Qt6::GuiPrivate)
    target_compile_definitions(tst_ui PRIVATE FLIPPAD_TEST_QPA=1)
endif()
# O arquivo BLACKLIST do Qt Test: os dois testes que não se aplicam a esta versão, com o motivo de cada um.
configure_file(BLACKLIST "${CMAKE_CURRENT_BINARY_DIR}/BLACKLIST" COPYONLY)
add_test(NAME tst_ui COMMAND tst_ui)
set_tests_properties(tst_ui PROPERTIES ENVIRONMENT "${PAPERCRAFT_TEST_ENV};FLIPPAD_SEM_MONTAGEM=1" TIMEOUT 1200)

# tst_papercraft: o que é próprio desta versão (peças, estados das janelas, divisa, montagem, moldura do Stage).
add_executable(tst_papercraft tst_papercraft.cpp Rig.h)
flippad_set_warnings(tst_papercraft)
target_link_libraries(tst_papercraft PRIVATE papercraft_core Qt6::Test)
target_compile_definitions(tst_papercraft PRIVATE FLIPPAD_QML_DIR="${PROJECT_BINARY_DIR}/qml")
add_test(NAME tst_papercraft COMMAND tst_papercraft)
set_tests_properties(tst_papercraft PROPERTIES ENVIRONMENT "${PAPERCRAFT_TEST_ENV}" TIMEOUT 600)

# tst_abertura: a abertura 3D (a maquete). Roda com o desenho por software e, de novo, com a cena gráfica da placa de vídeo:
# o QRhi "null" faz tudo menos acender os pontos na tela, então as texturas e os nós são exercitados sem placa nenhuma.
add_executable(tst_abertura tst_abertura.cpp Rig.h)
flippad_set_warnings(tst_abertura)
target_link_libraries(tst_abertura PRIVATE papercraft_core Qt6::Test)
target_compile_definitions(tst_abertura PRIVATE FLIPPAD_QML_DIR="${PROJECT_BINARY_DIR}/qml")
add_test(NAME tst_abertura COMMAND tst_abertura)
set_tests_properties(tst_abertura PROPERTIES ENVIRONMENT "${PAPERCRAFT_TEST_ENV}" TIMEOUT 600)
set(_rhi_env ${PAPERCRAFT_TEST_ENV})
list(REMOVE_ITEM _rhi_env "QT_QUICK_BACKEND=software")
add_test(NAME tst_abertura_rhi COMMAND tst_abertura)
set_tests_properties(tst_abertura_rhi PROPERTIES ENVIRONMENT "${_rhi_env};QT_QUICK_BACKEND=rhi;QSG_RHI_BACKEND=null" TIMEOUT 600)

# tst_pinceis: a coleção Papercraft na interface (biblioteca, ajustes de cada material, desenhar em vários quadros).
add_executable(tst_pinceis tst_pinceis.cpp Rig.h)
flippad_set_warnings(tst_pinceis)
target_link_libraries(tst_pinceis PRIVATE papercraft_core Qt6::Test)
target_compile_definitions(tst_pinceis PRIVATE FLIPPAD_QML_DIR="${PROJECT_BINARY_DIR}/qml")
add_test(NAME tst_pinceis COMMAND tst_pinceis)
set_tests_properties(tst_pinceis PROPERTIES ENVIRONMENT "${PAPERCRAFT_TEST_ENV}" TIMEOUT 600)

# tst_materials: os pincéis de papel no motor (tests/tst_materials.cpp, o mesmo do projeto atual).
add_executable(tst_materials "${FLIPPAD_ROOT}/tests/tst_materials.cpp")
target_link_libraries(tst_materials PRIVATE flippad_appcore Qt6::Test)
add_test(NAME tst_materials COMMAND tst_materials)
set_tests_properties(tst_materials PROPERTIES ENVIRONMENT "${PAPERCRAFT_TEST_ENV}" TIMEOUT 600)

# tst_startup: o teste da abertura do projeto atual, sem mudança, abrindo o executável da PaperCraft como o usuário abre
# (com o laço de desenho básico e com o de linha separada, que é o do Android).
add_executable(tst_startup "${FLIPPAD_ROOT}/tests/tst_startup.cpp")
target_link_libraries(tst_startup PRIVATE flippad_appcore Qt6::Test)
add_dependencies(tst_startup flippad_papercraft)
target_compile_definitions(tst_startup PRIVATE FLIPPAD_APP_PATH="$<TARGET_FILE:flippad_papercraft>")
add_test(NAME tst_startup COMMAND tst_startup)
set_tests_properties(tst_startup PROPERTIES ENVIRONMENT "${PAPERCRAFT_TEST_ENV}" TIMEOUT 600)

# O autoteste do próprio aplicativo: abre, cria um projeto, desenha um traço e confere o desenho na tela e no arquivo.
add_test(NAME autoteste COMMAND flippad_papercraft --self-test "${CMAKE_CURRENT_BINARY_DIR}/autoteste.png")
set_tests_properties(autoteste PROPERTIES ENVIRONMENT "${PAPERCRAFT_TEST_ENV}" TIMEOUT 300)

# tst_idiomas: os dez idiomas (a troca na hora, em todas as telas; os arquivos completos; plurais, números e datas).
add_executable(tst_idiomas tst_idiomas.cpp Rig.h)
flippad_set_warnings(tst_idiomas)
target_link_libraries(tst_idiomas PRIVATE papercraft_core Qt6::Test)
target_compile_definitions(tst_idiomas PRIVATE FLIPPAD_QML_DIR="${PROJECT_BINARY_DIR}/qml" FLIPPAD_SOURCE_DIR="${FLIPPAD_ROOT}")
add_test(NAME tst_idiomas COMMAND tst_idiomas)
set_tests_properties(tst_idiomas PROPERTIES ENVIRONMENT "${PAPERCRAFT_TEST_ENV}" TIMEOUT 900)

# tst_configuracoes: as Configurações e o que elas ligam: sons, acessibilidade, teclado, leitor de tela e tutorial.
add_executable(tst_configuracoes tst_configuracoes.cpp Rig.h)
flippad_set_warnings(tst_configuracoes)
target_link_libraries(tst_configuracoes PRIVATE papercraft_core Qt6::Test)
target_compile_definitions(tst_configuracoes PRIVATE FLIPPAD_QML_DIR="${PROJECT_BINARY_DIR}/qml")
add_test(NAME tst_configuracoes COMMAND tst_configuracoes)
set_tests_properties(tst_configuracoes PROPERTIES ENVIRONMENT "${PAPERCRAFT_TEST_ENV}" TIMEOUT 900)
