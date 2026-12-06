include(../../../deps/WECore/WEPaths.pri)

QT += core gui widgets
QT += statemachine
CONFIG += c++20

TEMPLATE = lib
CONFIG += plugin
TARGET = PortionPlugin

LIBS += -luser32 -lshell32

win32 {
    CONFIG(debug, debug|release) {
        DESTDIR = ../../../src/debug/$$WE_PACKAGES_DIR/Sortition
    } else {
        DESTDIR = ../../../src/release/$$WE_PACKAGES_DIR/Sortition
    }
}
win32:CONFIG(release, debug|release): LIBS += -L../../../src/release -lwecore -lsortitioncore
else:win32:CONFIG(debug, debug|release): LIBS += -L../../../src/debug/ -lwecore -lsortitioncore
unix {
    target.path = $$[QT_INSTALL_PLUGINS]/generic
}
!isEmpty(target.path): INSTALLS += target

INCLUDEPATH += ../../../deps/WECore/include
include(../../../deps/WECore/WECore.pri)
INCLUDEPATH += ../../../deps/SortitionCore/include

SOURCES += \
    portionplugin.cpp

HEADERS += \
    portionplugin.h

DISTFILES += \
    metadata.json