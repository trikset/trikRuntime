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

#include <QtCore/QString>
#include <QtCore/QVector>

#include <trikHal/rknnSessionInterface.h>

#include "detectionTypes.h"

namespace trikControl {

/// Converts raw RKNN detection outputs into a common DetectionList.
///
/// A decoder is bound to one model output layout. setup() validates the model
/// metadata once after load, and decode() is then called for every inference on
/// the worker thread. Decoders are not internally synchronized: a single
/// instance belongs to a single worker.
class DetectionDecoder
{
public:
	virtual ~DetectionDecoder() = default;

	/// Validates the model input/output metadata and prepares internal state.
	///
	/// @param outputs model output descriptions from RknnSessionInterface::outputs();
	/// @param input model input description from RknnSessionInterface::input();
	/// @param classCount number of classes from the labels file;
	/// @param config thresholds and result limits;
	/// @param error receives a human-readable reason on failure.
	virtual bool setup(const QVector<trikHal::RknnTensorInfo> &outputs, const trikHal::RknnTensorInfo &input,
		int classCount, const DetectionConfig &config, QString *error) = 0;

	/// Decodes one inference result into @p out.
	///
	/// @p outputs contains borrowed float32 views owned by the RKNN session,
	/// valid only for the duration of this call. On failure @p out is cleared
	/// and @p error receives a human-readable reason.
	virtual bool decode(const QVector<trikHal::RknnOutputView> &outputs, DetectionList &out, QString *error) = 0;
};

} // namespace trikControl
