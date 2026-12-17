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

include(../common.pri)

INCLUDEPATH += \
	$$PWD/../../trikControl/src \
	$$PWD/../../trikControl/include/trikControl \
	$$PWD/../../trikHal/include/trikHal \
	$$PWD/../../trikHal/src/stub \

QMAKE_CXXFLAGS += -isystem $$PWD/../../thirdparty/eigen

HEADERS += \
	$$PWD/stubs/fakeHardwareAbstraction.h \
	$$PWD/stubs/fakeIio.h \

SOURCES += \
	$$PWD/magnetometerCalibrationTest.cpp \
	$$PWD/stubs/fakeHardwareAbstraction.cpp \
	$$PWD/stubs/fakeIio.cpp \

implementationIncludes(trikKernel trikControl trikHal tests/testUtils)
links(trikKernel trikControl trikHal testUtils)
