# Copyright 2014 - 2016 CyberTech Labs Ltd.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#   http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

TEMPLATE = lib

include(../global.pri)
DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x050F00

QT += widgets xml
greaterThan(QT_MAJOR_VERSION, 5): QT += core5compat

HEADERS += \
	$$PWD/include/trikKernel/applicationInitHelper.h \
	$$PWD/include/trikKernel/configurer.h \
	$$PWD/include/trikKernel/coreDumping.h \
	$$PWD/include/trikKernel/debug.h \
	$$PWD/include/trikKernel/deinitializationHelper.h \
	$$PWD/include/trikKernel/differentOwnerPointer.h \
	$$PWD/include/trikKernel/fileUtils.h \
	$$PWD/include/trikKernel/loggingHelper.h \
	$$PWD/include/trikKernel/commandLineParser.h \
	$$PWD/include/trikKernel/paths.h \
	$$PWD/include/trikKernel/rcReader.h \
	$$PWD/include/trikKernel/synchronizedVar.h \
	$$PWD/include/trikKernel/timeVal.h \
	$$PWD/include/trikKernel/translationsHelper.h \
	$$PWD/include/trikKernel/version.h \
	$$PWD/include/trikKernel/videoUtils.h \
	$$PWD/include/trikKernel/fpsCounter.h \
	$$PWD/include/trikKernel/asyncProcessPool.h \
	$$PWD/include/trikKernel/exceptions/failedToOpenFileException.h \
	$$PWD/include/trikKernel/exceptions/failedToParseXmlException.h \
	$$PWD/include/trikKernel/exceptions/internalErrorException.h \
	$$PWD/include/trikKernel/exceptions/malformedConfigException.h \
	$$PWD/include/trikKernel/exceptions/trikRuntimeException.h \
	$$PWD/include/trikKernel/trikKernelDeclSpec.h \
	$$PWD/include/trikKernel/threadDispatch.h

SOURCES += \
	$$PWD/src/applicationInitHelper.cpp \
	$$PWD/src/commandLineParser.cpp \
	$$PWD/src/configurer.cpp \
	$$PWD/src/debug.cpp \
	$$PWD/src/deinitializationHelper.cpp \
	$$PWD/src/fileUtils.cpp \
	$$PWD/src/loggingHelper.cpp \
	$$PWD/src/rcReader.cpp \
	$$PWD/src/translationsHelper.cpp \
	$$PWD/src/asyncProcessPool.cpp

OTHER_FILES += \
	$$PWD/stubTrikRc \

!trik_not_brick {
	SOURCES += \
		$$PWD/src/paths.cpp \
                $$PWD/src/coreDumping.cpp \
} else {
	SOURCES += \
		$$PWD/src/paths_stub.cpp \
                $$PWD/src/coreDumping_stub.cpp \

	copyToDestdir($$PWD/stubTrikRc, now)
	copyToDestdir($$PWD/stubHostname, now)
}

DEFINES += TRIKKERNEL_LIBRARY

#TRANSLATIONS += \
#    $$PWD/../translations/trikRuntime_fr.ts \
#    $$PWD/../translations/trikRuntime_ru.ts \

links(trikRuntimeQsLog)
installs()
