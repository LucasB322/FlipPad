add_library(flippad_animation STATIC
    IClock.h
    PlaybackController.h PlaybackController.cpp)
flippad_set_warnings(flippad_animation)
target_include_directories(flippad_animation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(flippad_animation PUBLIC flippad_domain)
