# Copyright 2026 CyberTech Labs Ltd.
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
TARGET = trikDsp

include(../global.pri)
PROJECT_NAME = trikDsp # Preserve the public header install directory.
DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x050F00

DEFINES += TRIKDSP_LIBRARY

INCLUDEPATH += $$PWD/include/trikDsp \
	$$PWD/trik-media-sensors/shared/include

PUBLIC_HEADERS += \
	$$PWD/include/trikDsp/trikDspDeclSpec.h \
	$$PWD/include/trikDsp/dspTypes.h \
	$$PWD/include/trikDsp/dspClient.h \
	$$PWD/include/trikDsp/dspSource.h

SOURCES += $$PWD/src/dspClient.cpp
HEADERS += $$PWD/src/dspClient_p.h

!trik_not_brick {
	SOURCES += $$PWD/src/dspClientImpl.cpp
	HEADERS += $$PWD/src/dspConverters.h $$PWD/src/dspWorkerProtocol.h
} else {
	DEFINES += TRIK_DSP_STUB
}

links(trikRuntimeQsLog trikHal)
interfaceIncludes(trikHal trikKernel)

installs()
