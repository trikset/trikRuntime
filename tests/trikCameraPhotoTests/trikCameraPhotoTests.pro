# Copyright 2018 Ivan Tylyandin and CyberTech Labs Ltd.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at

#     http://www.apache.org/licenses/LICENSE-2.0

# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

include(../common.pri)

HEADERS += \
	$$PWD/trikCameraPhotoImitationTest.h

SOURCES += \
	$$PWD/trikCameraPhotoImitationTest.cpp

implementationIncludes(trikKernel trikControl tests/testUtils)
links(trikKernel trikControl trikHal testUtils)

# These tests link private CameraManager and stub HAL symbols (not DLL exports).
trik_not_brick:!win32 {
	HEADERS += $$PWD/mocks/cameraHalMock.h
	SOURCES += $$PWD/cameraManagerTest.cpp
	INCLUDEPATH += $$PWD/../../trikControl $$PWD/../../trikHal/include/trikHal $$PWD/../../trikHal/src/stub
	implementationIncludes(trikHal)
}
