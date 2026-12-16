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

#include <QtCore/QRectF>
#include <QtCore/QVector>

namespace trikControl {

/// One detected object in model input coordinates.
///
/// The decoder produces boxes in pixels of the model input image (for example
/// 640x640). The sensor scales them to the source camera frame before exposing
/// them to scripts.
struct Detection {
	/// Index into the sensor's labels list.
	int classIndex = -1;
	/// Maximum class score for this candidate, 0..1.
	float confidence = 0.0f;
	/// Axis-aligned box in model input pixels: left, top, right, bottom.
	QRectF box;
};

using DetectionList = QVector<Detection>;

/// Detection model family/profile selected for a decoder.
///
/// The format is an explicit model contract. There is no auto-detection: the
/// caller must know which export layout the loaded model uses.
enum class DetectionModelFormat {
	/// Detection with split heads and DFL boxes: [1,64,S,S] + [1,C,S,S].
	SplitDfl,
};

/// Post-processing parameters shared by detection decoders.
struct DetectionConfig {
	/// Candidates below this score are dropped.
	float confidenceThreshold = 0.25f;
	/// Class-wise NMS Intersection-over-Union threshold.
	float nmsIouThreshold = 0.45f;
	/// Maximum number of detections returned per frame.
	int maxDetections = 30;
};

} // namespace trikControl
