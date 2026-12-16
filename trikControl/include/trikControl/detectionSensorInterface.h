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

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QVariantList>

#include "deviceInterface.h"

#include <trikControl/trikControlDeclSpec.h>
#include <trikControl/videoSensorStopFlags.h>

namespace trikControl {

/// Continuous object detection on a camera.
///
/// The sensor loads a detection model and its labels, runs it on every camera
/// frame, and exposes the latest list of detected objects. The model format is
/// an explicit contract, not auto-detected: the caller must pass the format
/// identifier understood by the loaded model.
class TRIKCONTROL_EXPORT DetectionSensorInterface : public QObject, public DeviceInterface
{
	Q_OBJECT

Q_SIGNALS:
	/// Emitted when the sensor is stopped.
	void stopped();

public Q_SLOTS:
	/// Loads or replaces the detection model and its labels.
	///
	/// @param modelPath path to the .rknn model; relative paths are resolved
	///        against the media directory when the file does not exist as given;
	/// @param labelsPath path to the class labels file; when empty, labels.txt
	///        next to the model is used;
	/// @param format explicit model output format, currently "split-dfl".
	///
	/// Returns false when the model, labels, or format cannot be loaded.
	virtual bool load(const QString &modelPath, const QString &labelsPath, const QString &format) = 0;

	/// Starts the camera and continuous detection.
	/// @param showOnDisplay - true if the camera preview should be drawn on the robot display.
	virtual void init(bool showOnDisplay) = 0;

	/// Stops detection until init() is called again.
	/// @param flags - how far to tear the camera down (StopAll by default), OR-ed
	///                from VideoSensorStopFlag.
	virtual void stop(int flags = trikControl::StopAll) = 0; // NOLINT(google-default-arguments)

	/// Enables or disables the bounding-box overlay on the video preview.
	virtual void showBoxes(bool show) = 0;

	/// Hides the bounding-box overlay if it is shown.
	virtual void hideBoxes() = 0;

public:
	/// Latest detected objects as a list of maps.
	///
	/// Each map contains:
	/// - "label"      - class name from the labels file;
	/// - "index"      - class index in the model;
	/// - "confidence" - confidence in percent (0..100);
	/// - "x", "y"     - top-left corner in source camera pixels;
	/// - "width", "height" - box size in source camera pixels.
	///
	/// The list is ordered from the highest confidence down. Returns an empty
	/// list before the first result.
	[[nodiscard]] Q_INVOKABLE virtual QVariantList detections() const = 0;

	/// Number of detected objects in the latest result.
	[[nodiscard]] Q_INVOKABLE virtual int objectCount() const = 0;
};

}

Q_DECLARE_METATYPE(trikControl::DetectionSensorInterface *) // NOLINT(misc-no-recursion)
