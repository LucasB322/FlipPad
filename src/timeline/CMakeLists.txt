add_library(flippad_timeline STATIC
    TimelineModel.h TimelineModel.cpp
    FrameSelection.h FrameSelection.cpp
    TickModel.h TickModel.cpp
    LayerListModel.h LayerListModel.cpp)
flippad_set_warnings(flippad_timeline)
target_include_directories(flippad_timeline PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(flippad_timeline PUBLIC flippad_domain)
