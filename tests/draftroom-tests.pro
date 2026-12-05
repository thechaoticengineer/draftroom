QT += quick quickcontrols2 testlib
CONFIG += c++17 testcase
TARGET = draftroom-tests
INCLUDEPATH += ../src

HEADERS += ../src/drafts.h
SOURCES += drafts-test.cpp ../src/drafts.cpp
