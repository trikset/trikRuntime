/* Copyright 2026 CyberTech Labs Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License. */

#include "videoSensorManager.h"

#include <utility>

#include <trikKernel/configurer.h>
#include <QsLog.h>

#include <trikHal/hardwareAbstractionInterface.h>
#include <trikControl/videoPreviewSink.h>

#include "classifierSensor.h"
#include "colorSensor.h"
#include "lineSensor.h"
#include "objectSensor.h"

namespace trikControl {

namespace {

template<typename Sensor>
void deleteSensors(QHash<int, Sensor *> &sensors)
{
	qDeleteAll(sensors);
	sensors.clear();
}

template<typename Sensor>
void stopSensors(QHash<int, Sensor *> &sensors)
{
	for (auto *sensor : qAsConst(sensors)) {
		sensor->stop(StopAll);
	}
}

template<typename Sensor>
void stopSensorOnPort(QHash<int, Sensor *> &sensors, int portId)
{
	const auto it = sensors.find(portId);
	if (it != sensors.end()) {
		(*it)->stop(StopAll);
	}
}

template<typename Sensor, typename... Args>
void addSensor(QHash<int, Sensor *> &sensors, int portId, Args &&...args)
{
	if (!sensors.contains(portId)) {
		sensors.insert(portId, new Sensor(std::forward<Args>(args)...));
	}
}

template<typename Interface, typename Sensor>
[[nodiscard]] Interface *findSensor(const QHash<int, Sensor *> &sensors, int portId)
{
	const auto it = sensors.find(portId);
	return it == sensors.end() ? nullptr : *it;
}

} // namespace

VideoSensorManager::VideoSensorManager(const trikKernel::Configurer &configurer,
	trikHal::HardwareAbstractionInterface &hardwareAbstraction, const QSharedPointer<CameraManager> &cameraManager,
	std::shared_ptr<VideoPreviewSink> previewSink, QObject *parent)
	: QObject(parent)
	, mConfigurer(configurer)
	, mHardwareAbstractionInterface(hardwareAbstraction)
	, mCameraManager(cameraManager)
	, mPreviewSink(std::move(previewSink))
	, mState(QStringLiteral("VideoSensorManager"))
{
	mState.ready();
}

VideoSensorManager::~VideoSensorManager()
{
	clear();
}

bool VideoSensorManager::checkManagerState(const QString &message) const
{
	if (!mState.isReady()) {
		QLOG_ERROR() << "VideoSensorManager: attempt to " << message << " on uninitialized";
		return false;
	}
	return true;
}

void VideoSensorManager::createSensor(const QString &port, const QString &deviceClass)
{
	const auto portId = mCameraManager->portId(port);
	if (portId < 0) {
		QLOG_ERROR() << "VideoSensorManager: unknown port" << port;
		return;
	}

	if (deviceClass == QStringLiteral("colorSensor")) {
		addSensor(mColorSensors, portId, port, mConfigurer, mCameraManager, mHardwareAbstractionInterface,
			mPreviewSink);
		return;
	}

	if (deviceClass == QStringLiteral("lineSensor")) {
		addSensor(mLineSensors, portId, port, mConfigurer, mCameraManager, mHardwareAbstractionInterface,
			mPreviewSink);
		return;
	}

	if (deviceClass == QStringLiteral("objectSensor")) {
		addSensor(mObjectSensors, portId, port, mConfigurer, mCameraManager, mHardwareAbstractionInterface,
			mPreviewSink);
		return;
	}

	if (deviceClass == QStringLiteral("classifierSensor")) {
		addSensor(mClassifierSensors, portId, port, mCameraManager, mHardwareAbstractionInterface,
			mPreviewSink);
		return;
	}

	QLOG_WARN() << "VideoSensorManager: unsupported video sensor class" << deviceClass << "on" << port;
}

void VideoSensorManager::create(const QString &port, const QString &deviceClass)
{
	if (!checkManagerState(QStringLiteral("create"))) {
		return;
	}
	createSensor(port, deviceClass);
}

void VideoSensorManager::stop()
{
	if (!checkManagerState(QStringLiteral("stop"))) {
		return;
	}

	stopSensors(mColorSensors);
	stopSensors(mLineSensors);
	stopSensors(mObjectSensors);
	stopSensors(mClassifierSensors);
}

void VideoSensorManager::clear()
{
	deleteSensors(mColorSensors);
	deleteSensors(mLineSensors);
	deleteSensors(mObjectSensors);
	deleteSensors(mClassifierSensors);
}

void VideoSensorManager::releasePort(const QString &port)
{
	const auto portId = mCameraManager->portId(port);

	stopSensorOnPort(mColorSensors, portId);
	stopSensorOnPort(mLineSensors, portId);
	stopSensorOnPort(mObjectSensors, portId);
	stopSensorOnPort(mClassifierSensors, portId);
}

bool VideoSensorManager::isVideoSensor(const QString &deviceClass)
{
	return deviceClass == QStringLiteral("colorSensor") || deviceClass == QStringLiteral("lineSensor")
	       || deviceClass == QStringLiteral("objectSensor") || deviceClass == QStringLiteral("classifierSensor");
}

ColorSensorInterface *VideoSensorManager::colorSensor(const QString &port)
{
	return findSensor<ColorSensorInterface>(mColorSensors, mCameraManager->portId(port));
}

LineSensorInterface *VideoSensorManager::lineSensor(const QString &port)
{
	return findSensor<LineSensorInterface>(mLineSensors, mCameraManager->portId(port));
}

ObjectSensorInterface *VideoSensorManager::objectSensor(const QString &port)
{
	return findSensor<ObjectSensorInterface>(mObjectSensors, mCameraManager->portId(port));
}

ClassifierSensorInterface *VideoSensorManager::classifierSensor(const QString &port)
{
	return findSensor<ClassifierSensorInterface>(mClassifierSensors, mCameraManager->portId(port));
}

} // namespace trikControl
