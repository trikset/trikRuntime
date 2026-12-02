#force as a shared library
DEFINES += QSLOG_IS_SHARED_LIBRARY

include(qslog/QsLogSharedLibrary.pro)

#override target for backward compatibility
TARGET = trikRuntimeQsLog
#do not add a version major number to a name of dll
CONFIG += skip_target_version_ext
include(../global.pri)
# qslog submodule uses Qt::endl which is disabled by the deprecation define
DEFINES -= QT_DISABLE_DEPRECATED_BEFORE=0x050F00
