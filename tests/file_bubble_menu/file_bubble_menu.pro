QT += widgets network testlib
CONFIG += testcase console c++17
CONFIG -= app_bundle
TEMPLATE = app
TARGET = file_bubble_menu_tests
INCLUDEPATH += ../../TianChat
SOURCES += tst_filebubble.cpp \
    ../../TianChat/bubbleframe.cpp \
    ../../TianChat/filebubble.cpp \
    ../../TianChat/ClickableLabel.cpp
HEADERS += ../../TianChat/filesavepaths.h \
    ../../TianChat/bubbleframe.h \
    ../../TianChat/filebubble.h \
    ../../TianChat/ClickableLabel.h
win32-msvc*:QMAKE_CXXFLAGS += /utf-8
