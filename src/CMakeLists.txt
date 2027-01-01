find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Qml StateMachine)

if(WIN32)
    set(WE_WIN32_GUI WIN32)
endif()

add_executable(WidgetExplorer ${WE_WIN32_GUI}
    CustomSettings.cpp
    lightwidget.cpp
    lightwidgetwindow.cpp
    main.cpp
    querymaindialog.cpp
    CustomSettings.h
    lightwidget.h
    lightwidgetwindow.h
    querymaindialog.h
    querymaindialog.ui
    resourse.qrc
    icons/we.ico
)

if(WIN32)
    set(WE_APP_RC "${CMAKE_CURRENT_BINARY_DIR}/WidgetExplorer.rc")
    file(WRITE "${WE_APP_RC}"
        "#include <windows.h>\n"
        "IDI_ICON1 ICON \"${CMAKE_CURRENT_SOURCE_DIR}/icons/we.ico\"\n"
    )
    target_sources(WidgetExplorer PRIVATE "${WE_APP_RC}")
endif()

target_compile_features(WidgetExplorer PRIVATE cxx_std_23)
target_link_libraries(WidgetExplorer PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Qml
    Qt6::StateMachine
    wecore
    wecore_embedded
)

if(WIN32)
    target_link_libraries(WidgetExplorer PRIVATE shell32)
endif()

set_target_properties(WidgetExplorer PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${WE_OUTPUT_DIR}"
)
