add_library(flippad_domain STATIC
    Ids.h TextElement.h AudioTrack.h Stroke.h Stroke.cpp AnimationSettings.h Layer.h
    CelContent.h CelContent.cpp
    MathConstants.h
    AnimationFrame.h
    Scene.h Scene.cpp
    AnimationDocument.h AnimationDocument.cpp)
flippad_set_warnings(flippad_domain)
target_include_directories(flippad_domain PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
# O domínio só conhece QtCore/QtGui (QColor): nenhuma dependência de Qt Quick/QML.
target_link_libraries(flippad_domain PUBLIC Qt6::Core Qt6::Gui)
