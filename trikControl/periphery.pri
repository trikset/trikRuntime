# Copyright 2026 CyberTech Labs Ltd.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

HEADERS += \
	$$PWD/src/communicatorCommand.h \
	$$PWD/src/communicatorProvider.h \
	$$PWD/src/i2cCommunicator.h \
	$$PWD/src/i2cCommunicatorInterface.h \
	$$PWD/src/mspBusAutoDetector.h \
	$$PWD/src/mspUsbCommunicator.h \
	$$PWD/src/nrfDriver.h \
	$$PWD/src/nrfUsbCommunicator.h \
	$$PWD/src/nrfUsbProtocol.h \
	$$PWD/src/peripheryCommunicatorInterface.h \
	$$PWD/src/peripheryDriverInterface.h

SOURCES += \
	$$PWD/src/communicatorProvider.cpp \
	$$PWD/src/i2cCommunicator.cpp \
	$$PWD/src/mspBusAutoDetector.cpp \
	$$PWD/src/mspUsbCommunicator.cpp \
	$$PWD/src/nrfDriver.cpp \
	$$PWD/src/nrfUsbCommunicator.cpp
