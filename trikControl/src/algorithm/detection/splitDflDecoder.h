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

#include "detectionDecoder.h"

namespace trikControl {

/// Decoder for detection models with split heads and DFL boxes.
///
/// Standard YOLOv8 detection exports use this layout. The decoder is chosen by
/// the explicit format passed to the factory; setup() then validates that the
/// loaded model actually matches this signature. The model exposes one or more feature scales (usually P3/P4/P5; P2/P6 variants add
/// more). On each scale it has a DFL tensor [1,64,S,S] (4 sides x 16 distance
/// bins), a class tensor [1,C,S,S] and an optional auxiliary tensor
/// [1,1,S,S]. The decoder treats each grid cell as one anchor-free candidate:
/// DFL -> four distances -> one box, class tensor -> one class and confidence.
/// Candidates are filtered by confidence and suppressed by class-wise NMS.
///
/// @section export_contract Export contract
/// Outputs must be grouped per scale and ordered consecutively as DFL,
/// classes, optional aux. The order is part of the model contract: a different
/// or interleaved layout is rejected instead of being guessed.
class SplitDflDecoder : public DetectionDecoder
{
public:
	bool setup(const QVector<trikHal::RknnTensorInfo> &outputs, const trikHal::RknnTensorInfo &input,
		int classCount, const DetectionConfig &config, QString *error) override;

	bool decode(const QVector<trikHal::RknnOutputView> &outputs, DetectionList &out, QString *error) override;

private:
	/// One feature scale: paired DFL/class outputs and their grid geometry.
	struct Scale {
		int dflOutput = -1;
		int classOutput = -1;
		int width = 0;
		int height = 0;
		float strideX = 0.0f;
		float strideY = 0.0f;
		trikHal::RknnLayout dflLayout = trikHal::RknnLayout::Nchw;
		trikHal::RknnLayout classLayout = trikHal::RknnLayout::Nchw;
	};

	/// Builds and validates the per-scale DFL/class pairings from model
	/// metadata. Called once by setup(). Enforces the fixed export order:
	/// per scale, consecutively DFL, classes, optional aux.
	bool setupScales(const QVector<trikHal::RknnTensorInfo> &outputs, const trikHal::RknnTensorInfo &input,
		QString *error);

	/// Decodes one feature scale into mCandidates. Called for every inference.
	bool decodeScale(const Scale &scale, const QVector<trikHal::RknnOutputView> &outputs, QString *error);

	/// Sorts candidates, applies class-wise NMS and clamps boxes to the model
	/// input. Called once per inference after all scales are decoded.
	void finalizeDetections(int inputWidth, int inputHeight, DetectionList &out);

	/// Reused candidate buffer to avoid per-frame allocations in steady state.
	DetectionList mCandidates;

	/// Reused per-cell best class score buffer for the contiguous NCHW pass.
	/// The winning class index is recomputed only for cells above threshold.
	QVector<float> mBestScores;

	QVector<Scale> mScales;
	/// Model input size in pixels, taken from the input tensor in setup().
	int mInputWidth = 0;
	int mInputHeight = 0;
	int mClassCount = 0;
	DetectionConfig mConfig;
};

} // namespace trikControl
