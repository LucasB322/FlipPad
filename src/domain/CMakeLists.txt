add_library(flippad_domain STATIC
    Ids.h TextElement.h AudioTrack.h MaterialSettings.h Stroke.h Stroke.cpp BrushJson.h BrushJson.cpp Effects.h Effects.cpp AnimationSettings.h Layer.h
    CelContent.h CelContent.cpp
    MathConstants.h
    SimdState.h SimdState.cpp
    Language.h Language.cpp
    Media.h Media.cpp
    AnimationFrame.h
    Scene.h Scene.cpp
    AnimationDocument.h AnimationDocument.cpp)
flippad_set_warnings(flippad_domain)
target_include_directories(flippad_domain PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
# O domínio só conhece QtCore/QtGui (QColor): nenhuma dependência de Qt Quick/QML.
target_link_libraries(flippad_domain PUBLIC Qt6::Core Qt6::Gui)
