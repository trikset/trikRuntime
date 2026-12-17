# Copyright 2015 Yurii Litvinov and CyberTech Labs Ltd.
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

PUBLIC_HEADERS += \
	$$PWD/include/trikHal/trikHalDeclSpec.h \
	$$PWD/include/trikHal/hardwareAbstractionInterface.h \
	$$PWD/include/trikHal/hardwareAbstractionFactory.h \
	$$PWD/include/trikHal/fifoInterface.h \
	$$PWD/include/trikHal/eventFileInterface.h \
	$$PWD/include/trikHal/inputDeviceFileInterface.h \
	$$PWD/include/trikHal/usbDeviceInterface.h \
	$$PWD/include/trikHal/peripheryI2cInterface.h \
	$$PWD/include/trikHal/mspUsbInterface.h \
	$$PWD/include/trikHal/outputDeviceFileInterface.h \
	$$PWD/include/trikHal/systemConsoleInterface.h \
	$$PWD/include/trikHal/iioFileInterface.h \
	$$PWD/include/trikHal/iioChannels.h \
	$$PWD/include/trikHal/iioChannelFormat.h \
	$$PWD/include/trikHal/VideoDeviceFileInterface.h \
	$$PWD/include/trikHal/dmaHeapInterface.h \
	$$PWD/include/trikHal/fbOutputInterface.h \
	$$PWD/include/trikHal/frameFormat.h \
	$$PWD/include/trikHal/frameBuffer.h \
	$$PWD/include/trikHal/framePool.h \
	$$PWD/include/trikHal/dmaFramePool.h \
	$$PWD/include/trikHal/framePoolAllocator.h \
	$$PWD/include/trikHal/rgaInterface.h \
	$$PWD/include/trikHal/rknnSessionInterface.h

!win32:!macx {
	packagesExist(librga) {
		CONFIG += link_pkgconfig
		PKGCONFIG += librga
		DEFINES += TRIK_HAS_RGA
	}

	PUBLIC_HEADERS += $$PWD/include/trikHal/physicalMemoryMapper.h
	HEADERS += \
		$$PWD/include/trikHal/physicalMemoryMapper.h \
		$$PWD/src/trik/trikFbOutput.h \
		$$PWD/src/trik/trikHardwareAbstraction.h \
		$$PWD/src/trik/trikI2c.h \
		$$PWD/src/trik/commonI2c.h \
		$$PWD/src/trik/trikMspUsb.h \
		$$PWD/src/trik/trikSystemConsole.h \
		$$PWD/src/trik/trikEventFile.h \
		$$PWD/src/trik/trikInputDeviceFile.h \
		$$PWD/src/trik/trikOutputDeviceFile.h \
		$$PWD/src/trik/trikFifo.h \
		$$PWD/src/trik/usbMsp/usbMSP430Interface.h \
		$$PWD/src/trik/usbMsp/usbMSP430Defines.h \
		$$PWD/src/trik/trikIIOFile.h \
		$$PWD/src/trik/trikVideoDevice.h \
		$$PWD/src/trik/videoDeviceFileBase.h \
		$$PWD/src/trik/trikDmaHeap.h \
		$$PWD/src/trik/trikDmaBuffer.h \
		$$PWD/src/trik/trikRga.h \
}

!trik_not_brick:trik_periphery_nrf {
	HEADERS += $$PWD/src/trik/trikUsbDevice.h
}

HEADERS += \
	$$PWD/src/stub/stubHardwareAbstraction.h \
	$$PWD/src/stub/stubUsbDevice.h \
	$$PWD/src/stub/stubPeripheryI2c.h \
	$$PWD/src/stub/stubMspUsb.h \
	$$PWD/src/stub/stubSystemConsole.h \
	$$PWD/src/stub/stubEventFile.h \
	$$PWD/src/stub/stubInputDeviceFile.h \
	$$PWD/src/stub/stubOutputDeviceFile.h \
	$$PWD/src/stub/stubFifo.h \
	$$PWD/src/stub/stubIIOFile.h \
	$$PWD/src/stub/stubVideoDeviceFile.h \
	$$PWD/src/stub/stubFbOutput.h \
	$$PWD/src/stub/stubDmaHeap.h \
	$$PWD/src/stub/stubRga.h \

!win32:!macx {
	SOURCES += \
		$$PWD/src/trik/trikHardwareAbstraction.cpp \
		$$PWD/src/trik/trikI2c.cpp \
		$$PWD/src/trik/commonI2c.cpp \
		$$PWD/src/trik/trikMspUsb.cpp \
		$$PWD/src/trik/trikSystemConsole.cpp \
		$$PWD/src/trik/trikEventFile.cpp \
		$$PWD/src/trik/trikInputDeviceFile.cpp \
		$$PWD/src/trik/trikOutputDeviceFile.cpp \
		$$PWD/src/trik/trikFifo.cpp \
		$$PWD/src/trik/usbMsp/usbMSP430Interface.cpp \
		$$PWD/src/trik/trikIIOFile.cpp \
		$$PWD/src/trik/trikVideoDevice.cpp \
		$$PWD/src/trik/videoDeviceFileBase.cpp \
		$$PWD/src/trik/trikDmaHeap.cpp \
		$$PWD/src/trik/trikDmaBuffer.cpp \
		$$PWD/src/trik/trikRga.cpp \
		$$PWD/src/trik/trikFbOutput.cpp \
		$$PWD/src/trik/physicalMemoryMapper.cpp \
}

SOURCES += \
	$$PWD/src/dmaFramePool.cpp \
	$$PWD/src/framePoolAllocator.cpp \
	$$PWD/src/stub/stubHardwareAbstraction.cpp \
	$$PWD/src/stub/stubUsbDevice.cpp \
	$$PWD/src/stub/stubPeripheryI2c.cpp \
	$$PWD/src/stub/stubMspUsb.cpp \
	$$PWD/src/stub/stubSystemConsole.cpp \
	$$PWD/src/stub/stubEventFile.cpp \
	$$PWD/src/stub/stubInputDeviceFile.cpp \
	$$PWD/src/stub/stubOutputDeviceFile.cpp \
	$$PWD/src/stub/stubFifo.cpp \
	$$PWD/src/stub/stubIIOFile.cpp \
	$$PWD/src/stub/stubVideoDeviceFile.cpp \
	$$PWD/src/stub/stubFbOutput.cpp \
	$$PWD/src/stub/stubDmaHeap.cpp \
	$$PWD/src/stub/stubRga.cpp \

!trik_not_brick {
	SOURCES += $$PWD/src/trik/hardwareAbstractionFactory.cpp
} else {
	SOURCES += $$PWD/src/stub/hardwareAbstractionFactory.cpp
}

# Common internal headers live under src/ and are included by name.
INCLUDEPATH += $$PWD/src

# The RKNN backend, session logic and stub backend are portable Qt code used
# by the HAL stub on every platform. Only non-stub Linux target builds enable
# the real runtime backend: rknn_api.h is needed at build time, while
# librknnrt.so is loaded with QLibrary at run time and is never linked.
HEADERS += \
	$$PWD/src/stub/stubRknnBackend.h \
	$$PWD/src/trik/rknnBackend.h \
	$$PWD/src/trik/trikRknnSession.h

SOURCES += \
	$$PWD/src/stub/stubRknnBackend.cpp \
	$$PWD/src/trik/rknnBackendLibrary.cpp \
	$$PWD/src/trik/trikRknnSession.cpp

!win32:!macx:!trik_not_brick {
	DEFINES += TRIK_HAS_RKNN
}

!trik_not_brick:trik_periphery_nrf {
	SOURCES += $$PWD/src/trik/trikUsbDevice.cpp
}

DEFINES += TRIKHAL_LIBRARY

links(trikRuntimeQsLog trikKernel)
implementationIncludes(trikKernel)

if (equals(QT_MAJOR_VERSION, 5)) {
	QT += widgets
}

installs()
