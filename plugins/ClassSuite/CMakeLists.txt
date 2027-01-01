find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets StateMachine Network CorePrivate)

add_library(SuiteMain MODULE
    suiteplugin.cpp
    suitemainwindow.cpp
    suiteplugin.h
    suitemainwindow.h
    resources.qrc
    metadata.json
)

target_link_libraries(SuiteMain
    PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::StateMachine
        Qt6::Network
        Qt6::CorePrivate
        wecore
        wecore_embedded
)

if(WIN32)
    target_link_libraries(SuiteMain PRIVATE user32 shell32)
endif()

set_target_properties(SuiteMain PROPERTIES
    PREFIX ""
    RUNTIME_OUTPUT_DIRECTORY "${WE_PACKAGES_DIR}/ClassSuite"
    LIBRARY_OUTPUT_DIRECTORY "${WE_PACKAGES_DIR}/ClassSuite"
)
