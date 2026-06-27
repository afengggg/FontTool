QT       += core gui

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++17

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    FontInfoReader.cpp \
    FontInstall.cpp \
    FontSearchWorker.cpp \
    buttondelegate.cpp \
    main.cpp \
    mainwindow.cpp

HEADERS += \
    FontInfoReader.h \
    FontInstall.h \
    FontSearchWorker.h \
    buttondelegate.h \
    mainwindow.h

FORMS += \
    mainwindow.ui

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

QT += widgets concurrent
LIBS += -lversion


win32 {
    LIBS += -lgdi32 -lshell32 -lole32
    DEFINES += WINVER=0x0601 _WIN32_WINNT=0x0601  # 指定Windows 7或更高版本
}
win32:mingw {
    LIBS += -lgdi32 -luser32
}
