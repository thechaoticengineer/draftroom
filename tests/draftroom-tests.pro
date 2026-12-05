QT += quick quickcontrols2 dbus testlib
CONFIG += c++17 testcase
TARGET = draftroom-tests
INCLUDEPATH += ../src

HEADERS += ../src/draftdocument.h ../src/drafts.h ../src/publishing.h ../src/review.h ../src/theme.h
SOURCES += drafts-test.cpp ../src/draftdocument.cpp ../src/drafts.cpp ../src/publishing.cpp ../src/review.cpp ../src/theme.cpp
RESOURCES += ../src/resources.qrc
