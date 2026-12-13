QT += core gui quick testlib
CONFIG += console c++17
CONFIG -= app_bundle
TARGET = keyboard_shortcuts
INCLUDEPATH += ../../app
SOURCES += main.cpp ../../app/settings/keyboardshortcuts.cpp
HEADERS += ../../app/settings/keyboardshortcuts.h
RESOURCES += ../../app/qml.qrc
