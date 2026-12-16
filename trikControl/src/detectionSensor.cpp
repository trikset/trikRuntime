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

#include "detectionSensor.h"

#include <QsLog.h>

#include <trikHal/hardwareAbstractionInterface.h>

#include "algorithm/detection/detectionTypes.h"
#include "algorithm/detectionSensorWorker.h"
#include "cameraManager.h"

using namespace trikControl;

namespace {

/// Maps the public format string to the decoder profile.
bool parseFormat(const QString &format, DetectionModelFormat *result)
{
	if (format == QStringLiteral("split-dfl")) {
		*result = DetectionModelFormat::SplitDfl;
		return true;
	}
	return false;
}

} // namespace

DetectionSensor::DetectionSensor(const QString &port, const QSharedPointer<CameraManager> &cameraManager,
	trikHal::HardwareAbstractionInterface &hardware, const std::shared_ptr<VideoPreviewSink> &previewSink)
	: mState("Detection Sensor on " + port)
	, mPort(port)
{
	const auto portId = cameraManager ? cameraManager->portId(port) : -1;
	if (portId < 0) {
		QLOG_ERROR() << "DetectionSensor: port" << port << "is not a configured videoDevice";
		mState.fail();
		return;
	}

	mWorker.reset(new DetectionSensorWorker(cameraManager, port, hardware, previewSink));
	mState.ready();
}

DetectionSensor::~DetectionSensor()
{
	if (mWorker) {
		mWorker->stop(StopAll);
	}
}

DetectionSensor::Status DetectionSensor::status() const
{
	return mState.status();
}

bool DetectionSensor::load(const QString &modelPath, const QString &labelsPath, const QString &format)
{
	if (mState.isFailed() || !mWorker) {
		return false;
	}

	auto decoderFormat = DetectionModelFormat::SplitDfl;
	if (!parseFormat(format, &decoderFormat)) {
		QLOG_ERROR() << "DetectionSensor: unsupported model format" << format << "on" << mPort;
		return false;
	}

	const auto wasStarted = mStarted;
	if (wasStarted) {
		mWorker->stop(StopAll);
		mStarted = false;
	}

	auto error = QString {};
	if (!mWorker->loadDetector(modelPath, labelsPath, decoderFormat, &error)) {
		QLOG_ERROR() << "DetectionSensor: failed to load model on" << mPort << ":" << error;
		mLoaded = false;
		return false;
	}

	mLoaded = true;

	if (wasStarted) {
		if (!mState.isReady()) {
			mState.ready();
		}
		mWorker->start(mShowOnDisplay);
		mStarted = true;
	}

	return true;
}

void DetectionSensor::init(bool showOnDisplay)
{
	if (mState.isFailed() || !mWorker || mWorker->isRunning()) {
		return;
	}

	if (!mLoaded) {
		QLOG_ERROR() << "DetectionSensor: no model loaded on" << mPort;
		return;
	}

	mShowOnDisplay = showOnDisplay;

	if (!mState.isReady()) {
		mState.ready();
	}

	mWorker->start(showOnDisplay);
	mStarted = true;
	QLOG_INFO() << "DetectionSensor: started on" << mPort;
}

// NOLINTNEXTLINE(google-default-arguments)
void DetectionSensor::stop(int flags)
{
	const auto releaseCamera = (flags & (StopStream | StopAll)) != 0;

	if (mWorker) {
		mWorker->stop(flags);
	}
	mStarted = false;

	if (releaseCamera && mState.isReady()) {
		mState.stop();
		mState.off();
	}

	Q_EMIT stopped();
}

QVariantList DetectionSensor::detections() const
{
	return mWorker ? mWorker->detections() : QVariantList {};
}

int DetectionSensor::objectCount() const
{
	return mWorker ? mWorker->objectCount() : 0;
}

void DetectionSensor::showBoxes(bool show)
{
	if (mWorker) {
		mWorker->showBoxes(show);
	}
}

void DetectionSensor::hideBoxes()
{
	if (mWorker) {
		mWorker->hideBoxes();
	}
}
