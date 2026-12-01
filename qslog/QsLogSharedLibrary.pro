#force as a shared library
DEFINES += QSLOG_IS_SHARED_LIBRARY

include(qslog/QsLogSharedLibrary.pro)

#override target for backward compatibility
TARGET = trikRuntimeQsLog
#do not add a version major number to a name of dll
CONFIG += skip_target_version_ext
include(../global.pri)

# Override output dir so consuming targets find the library via -L$$GLOBAL_DESTDIR
DESTDIR = $$GLOBAL_DESTDIR
