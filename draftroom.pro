QT += quick quickcontrols2 dbus
CONFIG += c++17
TARGET = draftroom

HEADERS += src/draftdocument.h src/drafts.h src/publishing.h src/review.h src/theme.h
SOURCES += src/main.cpp src/draftdocument.cpp src/drafts.cpp src/publishing.cpp src/review.cpp src/theme.cpp
RESOURCES += src/resources.qrc
