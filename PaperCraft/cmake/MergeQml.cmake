# Junta numa pasta da compilação as telas da PaperCraft (de qualquer subpasta) e as do projeto atual que ela não troca.
# Os arquivos são COPIADOS (só na pasta de compilação): editar um .qml, daqui ou da base, atualiza a cópia na próxima
# compilação. Devolve em <saida> a lista de caminhos.
#
# Nas cópias das telas reaproveitadas há quatro ajustes automáticos (os arquivos da base não são tocados):
#   - o material: PaperCard vira CraftCard (a mesma interface, com o volume do papelão);
#   - o movimento: as curvas com quique (Easing.OutBack e o overshoot) viram curvas que param no lugar (Easing.OutCubic);
#   - as camadas à parte (layer.enabled) das listas saem: serviam para recortar os ícones vetoriais, e aqui os ícones são
#     pintados. Elas gastavam uma imagem do tamanho do painel e, no renderizador por software, ficavam pretas ao crescer;
#   - a acessibilidade: o tamanho dos textos, o dos botões e o espaço entre eles passam a seguir as Configurações (Access),
#     como nas telas próprias, e a folha de papel do fundo perde a textura quando se pede uma aparência lisa.
# EXCLUDE: arquivos da base que a PaperCraft não usa (o protótipo 3D, que ela substitui).
function(papercraft_merge_qml out)
    cmake_parse_arguments(ARG "" "OUTPUT;OWN;BASE" "EXCLUDE" ${ARGN})
    file(GLOB_RECURSE own CONFIGURE_DEPENDS "${ARG_OWN}/*.qml")
    file(GLOB base CONFIGURE_DEPENDS "${ARG_BASE}/*.qml")
    set(names "")
    set(result "")
    foreach(file IN LISTS own)
        get_filename_component(name "${file}" NAME)
        if(name IN_LIST ARG_EXCLUDE) # quem copiou uma versão nova por cima da antiga pode ter ficado com ele
            message(STATUS "PaperCraft: ${file} é uma sobra de uma versão anterior e foi ignorado; pode apagar")
            continue()
        endif()
        if(name IN_LIST names)
            message(FATAL_ERROR "PaperCraft: dois arquivos com o nome ${name} (a QML usa o nome do arquivo como nome do tipo)")
        endif()
        list(APPEND names "${name}")
        configure_file("${file}" "${ARG_OUTPUT}/${name}" COPYONLY)
        list(APPEND result "${ARG_OUTPUT}/${name}")
    endforeach()
    set(reused 0)
    foreach(file IN LISTS base)
        get_filename_component(name "${file}" NAME)
        if(NOT name IN_LIST names AND NOT name IN_LIST ARG_EXCLUDE)
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
            file(READ "${file}" text)
            string(REPLACE "Easing.OutBack" "Easing.OutCubic" text "${text}")
            string(REPLACE "PaperCard {" "CraftCard {" text "${text}")
            # (Math.round: o tamanho da letra é um número inteiro; os da tabela do tema, theme.text..., já vêm ampliados)
            string(REGEX REPLACE "font\\.pixelSize: ([0-9]+)" "font.pixelSize: Math.round(\\1 * Access.textScale)" text "${text}")
            string(REGEX REPLACE "font\\.pixelSize: ([a-z][A-Za-z.]* \\? [0-9]+ : [0-9]+)" "font.pixelSize: Math.round((\\1) * Access.textScale)" text "${text}")
            string(REGEX REPLACE "([ {;])spacing: ([0-9]+)" "\\1spacing: Math.round(\\2 * Access.gap)" text "${text}")
            string(REGEX REPLACE "implicit(Width|Height): ([0-9]+)" "implicit\\1: Math.round(\\2 * Access.targetScale)" text "${text}")
            string(REPLACE "strength: 1.2\n" "strength: Access.flat ? 0 : 1.2\n" text "${text}")
            # o tema escuro: os papéis brancos (e uns poucos tingidos) que ficam atrás de letras na cor da tinta
            string(REPLACE "\"white\"\n" "(Access.dark ? \"#262B38\" : \"white\")\n" text "${text}")
            string(REPLACE "\"#F7F0DD\"" "(Access.dark ? \"#1B1F29\" : \"#F7F0DD\")" text "${text}")
            string(REPLACE "\"#CFE2FF\"" "(Access.dark ? \"#2A4A78\" : \"#CFE2FF\")" text "${text}")
            string(REPLACE "\"#E3EEFB\"" "(Access.dark ? \"#22344F\" : \"#E3EEFB\")" text "${text}")
            string(REPLACE "\"#FBE1DC\"" "(Access.dark ? \"#5A2A22\" : \"#FBE1DC\")" text "${text}")
            string(REPLACE "color: parent.current ? parent.look[0] : Qt.tint(parent.look[0], \"#99FFFFFF\")"
                           "color: Access.contrast ? (parent.current ? root.theme.blueSoft : root.theme.paper) : parent.current ? parent.look[0] : Qt.tint(parent.look[0], \"#99FFFFFF\")" text "${text}")
            if(text MATCHES "CraftCard {|Access\\.|Theme " AND NOT text MATCHES "import PaperCraft 1.0")
                if(text MATCHES "import FlipPad 1.0\n")
                    string(REPLACE "import FlipPad 1.0\n" "import FlipPad 1.0\nimport PaperCraft 1.0\n" text "${text}")
                else()
                    string(REGEX REPLACE "^import QtQuick\n" "import QtQuick\nimport PaperCraft 1.0\n" text "${text}")
                endif()
            endif()
            string(REGEX REPLACE ";[ ]*easing\\.overshoot:[ ]*[0-9.]+" "" text "${text}")
            string(REGEX REPLACE "\n[ ]*layer\\.enabled: true[^\n]*" "" text "${text}")
            set(before "")
            if(EXISTS "${ARG_OUTPUT}/${name}")
                file(READ "${ARG_OUTPUT}/${name}" before)
            endif()
            if(NOT text STREQUAL before) # só grava o que mudou (não recompila à toa)
                file(WRITE "${ARG_OUTPUT}/${name}" "${text}")
            endif()
            list(APPEND result "${ARG_OUTPUT}/${name}")
            math(EXPR reused "${reused} + 1")
        endif()
    endforeach()
    # o que sobrou de uma configuração anterior (arquivo renomeado) não pode continuar valendo
    file(GLOB present "${ARG_OUTPUT}/*.qml")
    foreach(file IN LISTS present)
        if(NOT file IN_LIST result)
            file(REMOVE "${file}")
        endif()
    endforeach()
    list(LENGTH names count)
    message(STATUS "PaperCraft: ${count} telas e componentes próprios, ${reused} reaproveitados do projeto atual")
    set(${out} "${result}" PARENT_SCOPE)
endfunction()
