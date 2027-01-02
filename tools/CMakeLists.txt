# Ferramenta de desenvolvimento (não faz parte do produto): captura da interface em PNG.
add_executable(flippad_shot screenshot.cpp)
flippad_set_warnings(flippad_shot)
target_link_libraries(flippad_shot PRIVATE flippad_appcore)
target_compile_definitions(flippad_shot PRIVATE FLIPPAD_QML_DIR="${PROJECT_SOURCE_DIR}/qml" FLIPPAD_EXAMPLES_DIR="${PROJECT_SOURCE_DIR}/examples")
# Marca (V.3 redesign): ícones das plataformas e folha de prova a partir dos SVGs de branding/.
add_executable(flippad_marca brand.cpp)
flippad_set_warnings(flippad_marca)
target_link_libraries(flippad_marca PRIVATE flippad_brand Qt6::Gui)
# Protótipo 3D do editor (dez/2026): a tela de papercraft para aprovar antes de aplicar ao aplicativo inteiro.
add_executable(flippad_prototipo prototype3d.cpp)
flippad_set_warnings(flippad_prototipo)
target_link_libraries(flippad_prototipo PRIVATE flippad_appcore)
target_compile_definitions(flippad_prototipo PRIVATE FLIPPAD_QML_DIR="${PROJECT_SOURCE_DIR}/qml")
