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

#pragma once

#include <functional>
#include <memory>

#include <QtCore/QSharedPointer>
#include <QtCore/QString>

#include "deviceInterface.h"
#include "deviceState.h"

namespace trikControl {

class CameraManager;
class NpuAlgorithmWorker;

/// Shared lifecycle for NPU video sensors (classifier and detection).
///
/// Validates the camera port, owns the model worker, and implements the common
/// status/start/stop/load-restart state machine. Concrete sensors keep their
/// public interface and only forward model loading and result getters.
///
/// Threading: init()/stop()/load() run on the control thread; the worker runs
/// its capture loop on its own thread and stops before load() swaps a model.
class NpuSensorController
{
public:
	/// Creates the sensor worker when @p port is a configured videoDevice.
	/// @param owner class name used in log messages;
	/// @param stateName human-readable device name for DeviceState;
	/// @param makeWorker constructs the typed worker only after port validation.
	NpuSensorController(const QString &port, const char *owner, const QString &stateName,
		const QSharedPointer<CameraManager> &cameraManager,
		const std::function<std::unique_ptr<NpuAlgorithmWorker>()> &makeWorker);
	~NpuSensorController();

	[[nodiscard]] DeviceInterface::Status status() const;

	/// Model worker, or nullptr when construction failed validation.
	[[nodiscard]] NpuAlgorithmWorker *worker() const;

	/// Camera port name.
	[[nodiscard]] QString port() const;

	/// Starts the worker when a model has been loaded, logging the outcome.
	void init(bool showOnDisplay);

	/// Stops the worker and updates the device state according to @p flags.
	/// The caller emits its sensor-specific stopped() signal.
	void stop(int flags);

	/// Stops a running worker, runs @p load with the worker, marks the model
	/// loaded on success and restarts the worker if it was running before.
	/// Returns false without calling @p load when the sensor is failed or has no
	/// worker.
	bool loadModel(const std::function<bool(NpuAlgorithmWorker *)> &load);

private:
	const char *mOwner;
	DeviceState mState;
	std::unique_ptr<NpuAlgorithmWorker> mWorker;
	QString mPort;
	bool mLoaded = false;
	bool mStarted = false;
	bool mShowOnDisplay = false;
};

} // namespace trikControl
