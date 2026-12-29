TEMPLATE = app
QT += qmltest quickcontrols2
CONFIG += qt c++17 testcase testcase_no_bundle no_testcase_installs
# Make qmake's test wrapper invoke ./trikGuiTests.exe under MinGW/MSYS Bash.
mingw: TEST_TARGET_DIR = .
DEFINES += QUICK_TEST_SOURCE_DIR=\\\"$$PWD\\\"
SOURCES += main.cpp
RESOURCES += ../../trikGui/trikGui.qrc
OTHER_FILES += $$files(tst_*.qml) $$files(stubs/com/trikGui/*)
