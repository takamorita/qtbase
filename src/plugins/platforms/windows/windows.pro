TARGET = qwindows

QT += \
    core-private gui-private \
    eventdispatcher_support-private \
    fontdatabase_support-private theme_support-private \
    edid_support-private

qtConfig(accessibility): QT += accessibility_support-private
qtConfig(vulkan): QT += vulkan_support-private

LIBS += -ldwmapi -lsetupapi
QMAKE_USE_PRIVATE += gdi32

include(windows.pri)
# Compile the patched font engine into the plugin instead of using the prebuilt static library.
include($$PWD/../../../platformsupport/fontdatabases/windows/windows.pri)
INCLUDEPATH += \
    $$PWD/../../../platformsupport/fontdatabases/windows \
    $$[QT_INSTALL_HEADERS]/freetype2

SOURCES +=  \
    main.cpp \
    qwindowsbackingstore.cpp \
    qwindowsgdiintegration.cpp \
    qwindowsgdinativeinterface.cpp

HEADERS +=  \
    qwindowsbackingstore.h \
    qwindowsgdiintegration.h \
    qwindowsgdinativeinterface.h

OTHER_FILES += windows.json

PLUGIN_TYPE = platforms
PLUGIN_CLASS_NAME = QWindowsIntegrationPlugin
!equals(TARGET, $$QT_DEFAULT_QPA_PLUGIN): PLUGIN_EXTENDS = -
load(qt_plugin)
