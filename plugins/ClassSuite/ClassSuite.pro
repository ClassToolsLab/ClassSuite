include(../../deps/WECore/WEPaths.pri)

QT += core gui widgets
QT += statemachine
QT += network
# 插件数据目录的导入导出复用 Qt 自带的 zip 读写（与 WPluginPackager 一致）。
QT += core-private
CONFIG += c++20

TEMPLATE = lib
CONFIG += plugin
TARGET = SuiteMain

LIBS += -luser32 -lshell32

win32 {
    CONFIG(debug, debug|release) {
        DESTDIR = ../../src/debug/$$WE_PACKAGES_DIR/ClassSuite
    } else {
        DESTDIR = ../../src/release/$$WE_PACKAGES_DIR/ClassSuite
    }
}
win32:CONFIG(release, debug|release): LIBS += -L../../src/release -lwecore
else:win32:CONFIG(debug, debug|release): LIBS += -L../../src/debug/ -lwecore

unix {
    target.path = $$[QT_INSTALL_PLUGINS]/generic
}
!isEmpty(target.path): INSTALLS += target

INCLUDEPATH += ../../deps/WECore/include
include(../../deps/WECore/WECore.pri)

SOURCES += \
    suiteplugin.cpp \
    suitemainwindow.cpp

HEADERS += \
    suiteplugin.h \
    suitemainwindow.h

RESOURCES += \
    resources.qrc

DISTFILES += \
    metadata.json
