# Copyright 2013 - 2016 Yurii Litvinov and CyberTech Labs Ltd.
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
	$$PWD/include/trikControl/batteryInterface.h \
	$$PWD/include/trikControl/brickFactory.h \
	$$PWD/include/trikControl/brickInterface.h \
	$$PWD/include/trikControl/cameraDeviceInterface.h \
	$$PWD/include/trikControl/classifierSensorInterface.h \
	$$PWD/include/trikControl/colorSensorInterface.h \
	$$PWD/include/trikControl/detectionSensorInterface.h \
	$$PWD/include/trikControl/trikControlDeclSpec.h \
	$$PWD/include/trikControl/deviceInterface.h \
	$$PWD/include/trikControl/displayInterface.h \
	$$PWD/include/trikControl/displayWidgetInterface.h \
	$$PWD/include/trikControl/encoderInterface.h \
	$$PWD/include/trikControl/eventCodeInterface.h \
	$$PWD/include/trikControl/eventDeviceInterface.h \
	$$PWD/include/trikControl/eventInterface.h \
	$$PWD/include/trikControl/fifoInterface.h \
	$$PWD/include/trikControl/gamepadInterface.h \
	$$PWD/include/trikControl/keysInterface.h \
	$$PWD/include/trikControl/ledInterface.h \
	$$PWD/include/trikControl/lineSensorInterface.h \
	$$PWD/include/trikControl/motorInterface.h \
	$$PWD/include/trikControl/objectSensorInterface.h \
	$$PWD/include/trikControl/pwmCaptureInterface.h \
	$$PWD/include/trikControl/sensorInterface.h \
	$$PWD/include/trikControl/soundSensorInterface.h \
	$$PWD/include/trikControl/vectorSensorInterface.h \
	$$PWD/include/trikControl/videoSensorStopFlags.h \
	$$PWD/include/trikControl/videoPreviewTypes.h \
	$$PWD/include/trikControl/videoPreviewSink.h \
	$$PWD/include/trikControl/videoPreviewSource.h \
	$$PWD/include/trikControl/videoPreviewHub.h \
	$$PWD/include/trikControl/gyroSensorInterface.h \
	$$PWD/include/trikControl/magnetometerSensorInterface.h \
	$$PWD/include/trikControl/markerInterface.h \
	$$PWD/include/trikControl/i2cDeviceInterface.h \
	$$PWD/include/trikControl/utilities.h \
	$$PWD/include/trikControl/trikControlDeclSpec.h \
	$$PWD/include/trikControl/lidarInterface.h \
	$$PWD/include/trikControl/irCameraInterface.h \
#	$$PWD/include/trikControl/headingSensorInterface.h \

HEADERS += \
	$$PWD/src/abstractVirtualSensorWorker.h \
	$$PWD/src/analogSensor.h \
	$$PWD/src/audioSynthDevice.h \
	$$PWD/src/battery.h \
	$$PWD/src/boardImu.h \
	$$PWD/src/brick.h \
	$$PWD/src/cameraDevice.h \
	$$PWD/src/cameraImplementationInterface.h \
	$$PWD/src/classifierSensor.h \
	$$PWD/src/detectionSensor.h \
	$$PWD/src/colorSensor.h \
	$$PWD/src/lineSensor.h \
	$$PWD/src/objectSensor.h \
	$$PWD/src/algorithm/colorUtils.h \
	$$PWD/src/algorithm/classifierSensorWorker.h \
	$$PWD/src/algorithm/detectionSensorWorker.h \
	$$PWD/src/algorithm/detection/detectionDecoder.h \
	$$PWD/src/algorithm/detection/detectionDecoderFactory.h \
	$$PWD/src/algorithm/detection/detectionTypes.h \
	$$PWD/src/algorithm/detection/splitDflDecoder.h \
	$$PWD/src/algorithm/colorSensorWorker.h \
	$$PWD/src/algorithm/frameDrawingUtils.h \
	$$PWD/src/algorithm/cpuAlgorithmWorker.h \
	$$PWD/src/algorithm/videoAlgorithmWorker.h \
	$$PWD/src/algorithm/npuAlgorithmWorker.h \
	$$PWD/src/algorithm/npuExecutor.h \
	$$PWD/src/algorithm/lineSensorWorker.h \
	$$PWD/src/algorithm/objectDetector.h \
	$$PWD/src/algorithm/objectSensorWorker.h \
	$$PWD/src/configurerHelper.h \
	$$PWD/src/createDevice.h \
	$$PWD/src/deviceFactory.h \
	$$PWD/src/deviceState.h \
	$$PWD/src/digitalSensor.h \
	$$PWD/src/display.h \
	$$PWD/src/encoder.h \
	$$PWD/src/event.h \
	$$PWD/src/eventCode.h \
	$$PWD/src/eventDevice.h \
	$$PWD/src/eventDeviceWorker.h \
	$$PWD/src/fifo.h \
	$$PWD/src/gamepad.h \
	$$PWD/src/graphicsWidget.h \
	$$PWD/src/guiWorker.h \
	$$PWD/src/internalBrickInterface.h \
	$$PWD/src/internalDisplayInterface.h \
	$$PWD/src/keys.h \
	$$PWD/src/led.h \
	$$PWD/src/moduleLoader.h \
	$$PWD/src/i2cCommunicator.h \
	$$PWD/src/nrfUsbCommunicator.h \
	$$PWD/src/nrfUsbProtocol.h \
	$$PWD/src/nrfDriver.h \
	$$PWD/src/peripheryCommunicatorInterface.h \
	$$PWD/src/peripheryDriverInterface.h \
	$$PWD/src/communicatorCommand.h \
	$$PWD/src/communicatorProvider.h \
	$$PWD/src/transports/transportType.h \
	$$PWD/src/mspBusAutoDetector.h \
	$$PWD/src/mspUsbCommunicator.h \
	$$PWD/src/port/hardwarePort.h \
	$$PWD/src/port/peripheryPort.h \
	$$PWD/src/port/port.h \
	$$PWD/src/port/portLease.h \
	$$PWD/src/port/portManager.h \
	$$PWD/src/port/portMode.h \
	$$PWD/src/powerMotor.h \
	$$PWD/src/pwmCapture.h \
	$$PWD/src/port/pwmChannelLease.h \
	$$PWD/src/port/pwmChipResolver.h \
	$$PWD/src/rangeSensor.h \
	$$PWD/src/rangeSensorWorker.h \
	$$PWD/src/servoMotor/servoBase.h \
	$$PWD/src/servoMotor/servoCommunicator.h \
	$$PWD/src/servoMotor/servoInternal.h \
	$$PWD/src/soundSensor.h \
	$$PWD/src/videoSensorManager.h \
	$$PWD/src/videoPreviewModel.h \
	$$PWD/src/cameraManager.h \
	$$PWD/src/soundSensorWorker.h \
	$$PWD/src/tonePlayer.h \
	$$PWD/src/translation.h \
	$$PWD/src/vectorSensor.h \
	$$PWD/src/exceptions/incorrectDeviceConfigurationException.h \
	$$PWD/src/exceptions/incorrectStateChangeException.h \
	$$PWD/src/shapes/arc.h \
	$$PWD/src/shapes/ellipse.h \
	$$PWD/src/shapes/line.h \
	$$PWD/src/shapes/point.h \
	$$PWD/src/shapes/rectangle.h \
	$$PWD/src/shapes/shape.h \
	$$PWD/src/gyroSensor.h \
	$$PWD/src/magnetometerSensor.h \
	$$PWD/src/ellipsoidFit.h \
	$$PWD/src/qtCameraImplementation.h \
	$$PWD/src/imitationCameraImplementation.h \
	$$PWD/src/port/gpioLineLease.h \
	$$PWD/src/i2cDevice.h \
	$$PWD/src/port/iioDeviceResolver.h \
	$$PWD/src/fifoworker.h \
	$$PWD/src/datafilter.h \
	$$PWD/src/lidar.h \
	$$PWD/src/lidarWorker.h \
	$$PWD/src/irCamera.h \
	$$PWD/src/irCameraWorker.h \
	$$PWD/src/i2cCommunicatorInterface.h \

SOURCES += \
	$$PWD/src/abstractVirtualSensorWorker.cpp \
	$$PWD/src/analogSensor.cpp \
	$$PWD/src/battery.cpp \
	$$PWD/src/boardImu.cpp \
	$$PWD/src/brick.cpp \
	$$PWD/src/brickFactory.cpp \
	$$PWD/src/classifierSensor.cpp \
	$$PWD/src/detectionSensor.cpp \
	$$PWD/src/colorSensor.cpp \
	$$PWD/src/lineSensor.cpp \
	$$PWD/src/objectSensor.cpp \
	$$PWD/src/algorithm/classifierSensorWorker.cpp \
	$$PWD/src/algorithm/detectionSensorWorker.cpp \
	$$PWD/src/algorithm/detection/detectionDecoderFactory.cpp \
	$$PWD/src/algorithm/detection/splitDflDecoder.cpp \
	$$PWD/src/algorithm/colorSensorWorker.cpp \
	$$PWD/src/algorithm/cpuAlgorithmWorker.cpp \
	$$PWD/src/algorithm/videoAlgorithmWorker.cpp \
	$$PWD/src/algorithm/npuAlgorithmWorker.cpp \
	$$PWD/src/algorithm/npuExecutor.cpp \
	$$PWD/src/algorithm/lineSensorWorker.cpp \
	$$PWD/src/algorithm/objectDetector.cpp \
	$$PWD/src/algorithm/objectSensorWorker.cpp \
	$$PWD/src/videoPreviewHub.cpp \
	$$PWD/src/videoPreviewModel.cpp \
	$$PWD/src/deviceFactory.cpp \
	$$PWD/src/deviceState.cpp \
	$$PWD/src/digitalSensor.cpp \
	$$PWD/src/display.cpp \
	$$PWD/src/encoder.cpp \
	$$PWD/src/event.cpp \
	$$PWD/src/eventCode.cpp \
	$$PWD/src/eventDevice.cpp \
	$$PWD/src/eventDeviceWorker.cpp \
	$$PWD/src/fifo.cpp \
	$$PWD/src/gamepad.cpp \
	$$PWD/src/graphicsWidget.cpp \
	$$PWD/src/guiWorker.cpp \
	$$PWD/src/keys.cpp \
	$$PWD/src/led.cpp \
	$$PWD/src/moduleLoader.cpp \
	$$PWD/src/i2cCommunicator.cpp \
	$$PWD/src/nrfUsbCommunicator.cpp \
	$$PWD/src/nrfDriver.cpp \
	$$PWD/src/communicatorProvider.cpp \
	$$PWD/src/mspBusAutoDetector.cpp \
	$$PWD/src/mspUsbCommunicator.cpp \
	$$PWD/src/port/hardwarePort.cpp \
	$$PWD/src/port/peripheryPort.cpp \
	$$PWD/src/port/portLease.cpp \
	$$PWD/src/port/portManager.cpp \
	$$PWD/src/powerMotor.cpp \
	$$PWD/src/pwmCapture.cpp \
	$$PWD/src/port/pwmChannelLease.cpp \
	$$PWD/src/port/pwmChipResolver.cpp \
	$$PWD/src/rangeSensor.cpp \
	$$PWD/src/rangeSensorWorker.cpp \
	$$PWD/src/servoMotor/servoBase.cpp \
	$$PWD/src/servoMotor/servoCommunicator.cpp \
	$$PWD/src/servoMotor/servoInternal.cpp \
	$$PWD/src/soundSensor.cpp \
	$$PWD/src/soundSensorWorker.cpp \
	$$PWD/src/tonePlayer.cpp \
	$$PWD/src/translation.cpp \
	$$PWD/src/vectorSensor.cpp \
	$$PWD/src/shapes/ellipse.cpp \
	$$PWD/src/shapes/point.cpp \
	$$PWD/src/shapes/line.cpp \
	$$PWD/src/shapes/rectangle.cpp \
	$$PWD/src/shapes/arc.cpp \
	$$PWD/src/audioSynthDevice.cpp \
	$$PWD/src/gyroSensor.cpp \
	$$PWD/src/magnetometerSensor.cpp \
	$$PWD/src/cameraDevice.cpp \
	$$PWD/src/videoSensorManager.cpp \
	$$PWD/src/cameraManager.cpp \
	$$PWD/src/qtCameraImplementation.cpp \
	$$PWD/src/imitationCameraImplementation.cpp \
	$$PWD/src/cameraDeviceInterface.cpp \
	$$PWD/src/port/gpioLineLease.cpp \
	$$PWD/src/i2cDevice.cpp \
	$$PWD/src/port/iioDeviceResolver.cpp \
	$$PWD/src/utilities.cpp \
	$$PWD/src/brickInterface.cpp \
 \#	$$PWD/src/headingSensor.cpp \
	$$PWD/src/fifoworker.cpp \
	$$PWD/src/datafilter.cpp \
	$$PWD/src/lidar.cpp \
	$$PWD/src/lidarWorker.cpp \
	$$PWD/src/irCamera.cpp \
	$$PWD/src/irCameraWorker.cpp \

CONFIGS += \
	$$PWD/configs

OTHER_FILES += \
	$$CONFIGS \
	$$PWD/trikControlExport.pri \


DEFINES += TRIKCONTROL_LIBRARY

!win32:!macx {
	HEADERS += $$PWD/src/v4l2CameraImplementation.h
	SOURCES += $$PWD/src/v4l2CameraImplementation.cpp
}

QT += xml gui multimedia serialport
!greaterThan(QT_MAJOR_VERSION, 5): QT += quick

links(trikRuntimeQsLog trikKernel trikHal trik-mlx90640)
implementationIncludes(trikKernel trikHal)

INCLUDEPATH += $$PWD/src
INCLUDEPATH += $$GLOBAL_PWD/mlx90640-library/mlx90640-library/headers

QMAKE_CXXFLAGS += \
        -Wno-error=redundant-decls \

# Header-only Eigen (submodule) for the magnetometer hard/soft-iron ellipsoid
# fit. Treat it as a system include so its headers are not affected by the
# project's -Werror flags.
QMAKE_CXXFLAGS += -isystem $$PWD/../thirdparty/eigen

copyToDestdir( \
	$$CONFIGS \
	$$PWD/../media/ \
	, now \
)

installs()

installAdditionalConfigs($$CONFIGS)
installAdditionalSharedFiles($$PWD/../media)
