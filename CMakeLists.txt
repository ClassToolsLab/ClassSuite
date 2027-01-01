cmake_minimum_required(VERSION 3.21)

project(ClassSuite LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

if(WIN32)
    add_compile_definitions(UNICODE _UNICODE)
endif()
add_compile_definitions($<$<NOT:$<CONFIG:Debug>>:QT_NO_DEBUG>)

# Runtime output layout:
#   <build>/src/<debug|release>/{wecore.dll,WidgetExplorer.exe}
#   <build>/src/<debug|release>/packages/<ProductName>/<Plugin>.dll
set(WE_OUTPUT_DIR "${CMAKE_BINARY_DIR}/src/$<IF:$<CONFIG:Debug>,debug,release>")
set(WE_PACKAGES_DIR "${WE_OUTPUT_DIR}/packages")

find_package(Qt6 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Qml
    StateMachine
    Svg
    Network
    CorePrivate
    LinguistTools
)

add_subdirectory(deps/WECore)
add_subdirectory(deps/RosterCore)
add_subdirectory(deps/SortitionCore)
add_subdirectory(plugins/ClassPoints)
add_subdirectory(plugins/Sortition)
add_subdirectory(plugins/qfastgh)
add_subdirectory(plugins/ClassroomToolsMarket)
add_subdirectory(plugins/ClassSuite)
add_subdirectory(plugins/PlainSeat)
add_subdirectory(plugins/Timerly)
add_subdirectory(plugins/UniRoster)
add_subdirectory(plugins/QuickVote)
add_subdirectory(plugins/OnDuty)
add_subdirectory(src)
