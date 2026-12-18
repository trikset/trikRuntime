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

#include "npuSensorController.h"

#include <QtCore/QSharedPointer>

#include <QsLog.h>

#include "cameraManager.h"
#include "npuAlgorithmWorker.h"

using namespace trikControl;

NpuSensorController::NpuSensorController(const QString &port, const char *owner, const QString &stateName,
	const QSharedPointer<CameraManager> &cameraManager,
	const std::function<std::unique_ptr<NpuAlgorithmWorker>()> &makeWorker)
	: mOwner(owner)
	, mState(stateName)
	, mPort(port)
{
	const auto portId = cameraManager ? cameraManager->portId(port) : -1;
	if (portId < 0) {
		QLOG_ERROR() << mOwner << ": port" << port << "is not a configured videoDevice";
		mState.fail();
		return;
	}

	mWorker = makeWorker();
	mState.ready();
}

NpuSensorController::~NpuSensorController()
{
	if (mWorker) {
		mWorker->stop(StopAll);
	}
}

DeviceInterface::Status NpuSensorController::status() const
{
	return mState.status();
}

NpuAlgorithmWorker *NpuSensorController::worker() const
{
	return mWorker.get();
}

QString NpuSensorController::port() const
{
	return mPort;
}

void NpuSensorController::init(bool showOnDisplay)
{
	if (mState.isFailed() || !mWorker || mWorker->isRunning()) {
		return;
	}

	if (!mLoaded) {
		QLOG_ERROR() << mOwner << ": no model loaded on" << mPort;
		return;
	}

	mShowOnDisplay = showOnDisplay;
	if (!mState.isReady()) {
		mState.ready();
	}

	mWorker->start(showOnDisplay);
	mStarted = true;
	QLOG_INFO() << mOwner << ": started on" << mPort;
}

void NpuSensorController::stop(int flags)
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
}

bool NpuSensorController::loadModel(const std::function<bool(NpuAlgorithmWorker *)> &load)
{
	if (mState.isFailed() || !mWorker) {
		return false;
	}

	const auto wasStarted = mStarted;
	if (mStarted) {
		mWorker->stop(StopAll);
		mStarted = false;
	}

	if (!load(mWorker.get())) {
		mLoaded = false;
		return false;
	}

	mLoaded = true;
	if (!wasStarted) {
		return true;
	}

	if (!mState.isReady()) {
		mState.ready();
	}
	mWorker->start(mShowOnDisplay);
	mStarted = true;
	return true;
}
