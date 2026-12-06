include(../../../deps/WECore/WEPaths.pri)

QT += core gui widgets
QT += statemachine
QT += svg
CONFIG += c++20

TEMPLATE = lib
CONFIG += plugin
TARGET = SortitionMain

LIBS += -luser32 -lshell32

win32 {
    CONFIG(debug, debug|release) {
        DESTDIR = ../../../src/debug/$$WE_PACKAGES_DIR/Sortition
    } else {
        DESTDIR = ../../../src/release/$$WE_PACKAGES_DIR/Sortition
    }
}
win32:CONFIG(release, debug|release): LIBS += -L../../../src/release -lsortitioncore -lrostercore -lwecore
else:win32:CONFIG(debug, debug|release): LIBS += -L../../../src/debug/ -lsortitioncore -lrostercore -lwecore
unix {
    target.path = $$[QT_INSTALL_PLUGINS]/generic
}
!isEmpty(target.path): INSTALLS += target

INCLUDEPATH += ../../../deps/WECore/include
include(../../../deps/WECore/WECore.pri)
INCLUDEPATH += ../../../deps/SortitionCore/include
INCLUDEPATH += ../../../deps/RosterCore/include

SOURCES += \
    floatingball.cpp \
    miniwindow.cpp \
    pickpopup.cpp \
    sessiontabpage.cpp \
    sessiontabs.cpp \
    sortitionmain.cpp \
    sortitionmainwindow.cpp

HEADERS += \
    floatingball.h \
    miniwindow.h \
    pickpopup.h \
    sessiontabpage.h \
    sessiontabs.h \
    sortitionmain.h \
    sortitionmainwindow.h

RESOURCES += \
    resources.qrc

DISTFILES += \
    metadata.json