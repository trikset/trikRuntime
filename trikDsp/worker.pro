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

TEMPLATE = app
TARGET = trikDspWorker
QT = core

include(../global.pri)

MEDIA_SENSORS = $$PWD/trik-media-sensors
INCLUDEPATH += $$PWD/include/trikDsp \
	$$MEDIA_SENSORS/shared/include \
	$$MEDIA_SENSORS/ipc-libs/include \
	$$MEDIA_SENSORS/ipc-libs/specific-trik-include
LIBS += -L$$MEDIA_SENSORS/ipc-libs/lib -ltiipc -ltiipcutils -ltitransportrpmsg

SOURCES += src/dspWorker.cpp
HEADERS += src/dspWorkerProtocol.h

links(trikRuntimeQsLog)
interfaceIncludes(trikKernel)
installs()
