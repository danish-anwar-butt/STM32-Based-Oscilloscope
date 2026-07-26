QT       += core gui serialport printsupport

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++17

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    daqcontroller.cpp \
    main.cpp \
    mainwindow.cpp \
    qcustomplot.cpp

HEADERS += \
    daqcontroller.h \
    fftw3.h \
    mainwindow.h \
    qcustomplot.h

FORMS += \
    mainwindow.ui

QMAKE_CXXFLAGS += -Wa,-mbig-obj

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

win32 {
    # Adjust these two paths to wherever your FFTW3 install actually is.
    # If using vcpkg: typically <vcpkg_root>/installed/x64-windows/include
    # and .../lib, with the .lib name matching whatever vcpkg produced
    # (commonly fftw3.lib for the non-static build).
    #
    LIBS += -L$$PWD/fftw3/lib -lfftw3-3
}
unix {
    LIBS += -lfftw3
}
