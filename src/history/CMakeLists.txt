add_library(flippad_history STATIC
    Commands.h Commands.cpp
    BatchCommands.h BatchCommands.cpp
    UndoStack.h UndoStack.cpp)
flippad_set_warnings(flippad_history)
target_include_directories(flippad_history PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(flippad_history PUBLIC flippad_domain)
