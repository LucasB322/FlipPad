add_library(flippad_drawing STATIC
    Paper.h InputSample.h
    LayerComposite.h LayerComposite.cpp
    Filters.h Filters.cpp
    InputNormalizer.h InputNormalizer.cpp
    StrokeRasterizer.h StrokeRasterizer.cpp
    BrushDabs.h BrushDabs.cpp
    StrokeRenderer.h StrokeRenderer.cpp
    TextLayout.h TextLayout.cpp
    Stabilizer.h Stabilizer.cpp
    LruImageCache.h LruImageCache.cpp
    ContentRasterCache.h ContentRasterCache.cpp
    ThreadPriority.h ThreadPriority.cpp
    DrawingEngine.h DrawingEngine.cpp)
flippad_set_warnings(flippad_drawing)
target_include_directories(flippad_drawing PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(flippad_drawing PUBLIC flippad_domain)
