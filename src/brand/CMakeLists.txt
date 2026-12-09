# Identidade visual (V.3, redesign): lê as ilustrações SVG de branding/ (a fonte única da marca), gera as texturas do
# ateliê e desenha as telas de abertura. Só QtCore/QtGui: nada de Qt Quick (os itens visuais ficam na camada app).
add_library(flippad_brand STATIC
    SvgArt.h SvgArt.cpp
    Textures.h Textures.cpp
    SplashScenes.h SplashScenes.cpp)
flippad_set_warnings(flippad_brand)
target_include_directories(flippad_brand PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(flippad_brand PUBLIC flippad_domain Qt6::Gui)
# As ilustrações vão dentro do executável (":/branding/..."): logo, ícones e ferramentas.
file(GLOB FLIPPAD_BRAND_FILES CONFIGURE_DEPENDS
    ${PROJECT_SOURCE_DIR}/branding/*.svg
    ${PROJECT_SOURCE_DIR}/branding/ferramentas/*.svg)
qt_add_resources(flippad_brand "branding"
    PREFIX "/branding"
    BASE "${PROJECT_SOURCE_DIR}/branding"
    FILES ${FLIPPAD_BRAND_FILES})
