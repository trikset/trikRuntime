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

#include "splitDflDecoder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include <QtGlobal>

#include <QsLog.h>

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#	include <arm_neon.h>
#	define TRIK_SPLIT_DFL_NEON 1
#else
#	define TRIK_SPLIT_DFL_NEON 0
#endif

using namespace trikControl;

namespace {

/// DFL channels per cell: 4 sides x 16 distance bins.
constexpr auto dflChannels = 64;
/// Distance bins per box side, matching reg_max in the exported DFL head.
constexpr auto dflBins = 16;
/// Box sides in DFL order: left, top, right, bottom.
constexpr auto dflSides = 4;
/// Standard detection heads use P3/P4/P5. P2/P6 and custom variants expose
/// more scales, so this is a lower bound, not an exact count.
constexpr auto minimumScaleCount = 3;
/// Initial candidate capacity; the buffer is reused between frames.
constexpr auto initialCandidateCapacity = 2048;

/// Spatial geometry of one 4D model tensor, independent of its layout.
struct TensorGeometry {
	/// Grid width in cells.
	int width = 0;
	/// Grid height in cells.
	int height = 0;
	/// Channel count: 64 for DFL, C for classes.
	int channels = 0;
	/// True when the tensor has four usable dimensions.
	bool valid = false;
};

/// Best class for one grid cell.
struct ClassResult {
	/// Maximum class probability.
	float confidence = 0.0f;
	/// Index of that class.
	int classIndex = 0;
};

/// Extracts grid geometry from a 4D tensor.
TensorGeometry geometryOf(const trikHal::RknnTensorInfo &info)
{
	auto result = TensorGeometry {};
	if (info.dims.size() < 4) {
		QLOG_ERROR() << "SplitDflDecoder: expected a 4D tensor, got" << info.dims.size() << "dimensions";
		return result;
	}

	if (info.layout == trikHal::RknnLayout::Nchw) {
		result.channels = static_cast<int>(info.dims[1]);
		result.height = static_cast<int>(info.dims[2]);
		result.width = static_cast<int>(info.dims[3]);
	} else {
		result.height = static_cast<int>(info.dims[1]);
		result.width = static_cast<int>(info.dims[2]);
		result.channels = static_cast<int>(info.dims[3]);
	}

	result.valid = result.width > 0 && result.height > 0 && result.channels > 0;
	return result;
}

/// Converts 16 DFL logits into one continuous distance in grid cells.
float dflExpectation(const float *logits)
{
	auto maxValue = logits[0];
	for (auto i = 1; i < dflBins; ++i) {
		maxValue = std::max(maxValue, logits[i]);
	}

	auto sum = 0.0f;
	auto weighted = 0.0f;
	for (auto i = 0; i < dflBins; ++i) {
		const auto value = std::exp(logits[i] - maxValue);
		sum += value;
		weighted += static_cast<float>(i) * value;
	}

	return sum > 0.0f ? weighted / sum : 0.0f;
}

/// Finds the most probable class for one grid cell.
ClassResult bestClassAt(const float *classes, trikHal::RknnLayout layout, int classCount, int gridWidth, int gridHeight,
	int x, int y)
{
	const auto nchw = layout == trikHal::RknnLayout::Nchw;
	const auto classAt = [&](int channel) {
		return nchw ? classes[(channel * gridHeight + y) * gridWidth + x]
		            : classes[(y * gridWidth + x) * classCount + channel];
	};

	auto result = ClassResult {};
	result.confidence = classAt(0);
	for (auto channel = 1; channel < classCount; ++channel) {
		const auto score = classAt(channel);
		if (score > result.confidence) {
			result.confidence = score;
			result.classIndex = channel;
		}
	}
	return result;
}

/// dst[i] = max(dst[i], src[i]) for @p count elements. Vectorized on NEON so
/// the class scan issues 128-bit loads instead of scalar float loads.
void maxInto(float *dst, const float *src, int count)
{
#if TRIK_SPLIT_DFL_NEON
	auto i = 0;
	for (; i + 4 <= count; i += 4) {
		const auto current = vld1q_f32(dst + i);
		const auto incoming = vld1q_f32(src + i);
		vst1q_f32(dst + i, vmaxq_f32(current, incoming));
	}
	for (; i < count; ++i) {
		dst[i] = std::max(dst[i], src[i]);
	}
#else
	for (auto i = 0; i < count; ++i) {
		dst[i] = std::max(dst[i], src[i]);
	}
#endif
}

/// Recomputes the winning class for one cell of an NCHW class tensor.
///
/// Ties keep the lower channel index, matching bestClassAt() and the previous
/// single-pass scan. Called only for cells above the confidence threshold.
int argmaxNchw(const float *classes, int classCount, int cellCount, int cell)
{
	auto bestScore = classes[cell];
	auto bestClass = 0;
	for (auto channel = 1; channel < classCount; ++channel) {
		const auto score = classes[static_cast<std::size_t>(channel) * cellCount + cell];
		if (score > bestScore) {
			bestScore = score;
			bestClass = channel;
		}
	}
	return bestClass;
}

/// Decodes the four DFL side distributions for one grid cell.
std::array<float, dflSides> dflDistancesAt(const float *dfl, trikHal::RknnLayout layout, int gridWidth, int gridHeight,
	int x, int y)
{
	const auto nchw = layout == trikHal::RknnLayout::Nchw;
	auto result = std::array<float, dflSides> {};

	for (auto side = 0; side < dflSides; ++side) {
		auto logits = std::array<float, dflBins> {};
		for (auto bin = 0; bin < dflBins; ++bin) {
			const auto channel = side * dflBins + bin;
			logits[bin] = nchw ? dfl[(channel * gridHeight + y) * gridWidth + x]
			                   : dfl[(y * gridWidth + x) * dflChannels + channel];
		}
		result[side] = dflExpectation(logits.data());
	}

	return result;
}

/// Builds a box in model input pixels from one cell center and DFL distances.
QRectF boxFromCell(const std::array<float, dflSides> &distances, int x, int y, float strideX, float strideY)
{
	const auto left = distances[0] * strideX;
	const auto top = distances[1] * strideY;
	const auto right = distances[2] * strideX;
	const auto bottom = distances[3] * strideY;
	const auto centerX = (static_cast<float>(x) + 0.5f) * strideX;
	const auto centerY = (static_cast<float>(y) + 0.5f) * strideY;
	return {centerX - left, centerY - top, left + right, top + bottom};
}

/// Clamps a box to the model input rectangle.
void clampBox(QRectF &box, int inputWidth, int inputHeight)
{
	box.setLeft(qBound(qreal(0), box.left(), qreal(inputWidth)));
	box.setTop(qBound(qreal(0), box.top(), qreal(inputHeight)));
	box.setRight(qBound(qreal(0), box.right(), qreal(inputWidth)));
	box.setBottom(qBound(qreal(0), box.bottom(), qreal(inputHeight)));
}

/// Intersection-over-Union for two axis-aligned boxes.
float boxIou(const QRectF &left, const QRectF &right)
{
	const auto intersection = left.intersected(right);
	if (intersection.width() <= 0.0 || intersection.height() <= 0.0) {
		return 0.0f;
	}

	const auto intersectionArea = intersection.width() * intersection.height();
	const auto unionArea = left.width() * left.height() + right.width() * right.height() - intersectionArea;
	return unionArea > 0.0 ? static_cast<float>(intersectionArea / unionArea) : 0.0f;
}

/// Finds an output view by its RKNN index.
const trikHal::RknnOutputView *findView(const QVector<trikHal::RknnOutputView> &views, int index)
{
	for (const auto &view : views) {
		if (view.index == index) {
			return &view;
		}
	}
	return nullptr;
}

/// True when two tensors describe the same spatial grid.
bool sameGrid(const TensorGeometry &left, const TensorGeometry &right)
{
	return left.width == right.width && left.height == right.height;
}

/// Writes a human-readable error and returns false.
bool fail(QString *error, const QString &message)
{
	if (error) {
		*error = message;
	}
	return false;
}

/// Validates post-processing thresholds.
bool validateConfig(const DetectionConfig &config, QString *error)
{
	if (config.maxDetections <= 0) {
		return fail(error, QStringLiteral("split DFL: maxDetections must be positive"));
	}

	if (config.nmsIouThreshold < 0.0f || config.nmsIouThreshold > 1.0f) {
		return fail(error, QStringLiteral("split DFL: invalid NMS threshold"));
	}

	return true;
}

/// Sorts candidates, suppresses overlapping boxes of the same class and clamps
/// the survivors to the model input rectangle.
void selectDetections(DetectionList &candidates, const DetectionConfig &config, int inputWidth, int inputHeight,
	DetectionList &out)
{
	std::sort(candidates.begin(), candidates.end(),
		[](const Detection &left, const Detection &right) { return left.confidence > right.confidence; });

	out.reserve(qMin(config.maxDetections, candidates.size()));
	for (const auto &candidate : candidates) {
		if (out.size() >= config.maxDetections) {
			break;
		}

		const auto suppressed = std::any_of(out.cbegin(), out.cend(), [&](const Detection &kept) {
			return kept.classIndex == candidate.classIndex
			       && boxIou(kept.box, candidate.box) > config.nmsIouThreshold;
		});
		if (suppressed) {
			continue;
		}

		auto result = candidate;
		clampBox(result.box, inputWidth, inputHeight);
		out.append(result);
	}
}

} // namespace

bool SplitDflDecoder::setup(const QVector<trikHal::RknnTensorInfo> &outputs, const trikHal::RknnTensorInfo &input,
	int classCount, const DetectionConfig &config, QString *error)
{
	mScales.clear();
	mInput = input;
	mClassCount = classCount;
	mConfig = config;

	if (classCount <= 0) {
		return fail(error, QStringLiteral("split DFL: labels file is empty"));
	}

	if (!validateConfig(config, error)) {
		return false;
	}

	if (!setupScales(outputs, input, error)) {
		return false;
	}

	mCandidates.reserve(initialCandidateCapacity);
	return true;
}

bool SplitDflDecoder::setupScales(const QVector<trikHal::RknnTensorInfo> &outputs, const trikHal::RknnTensorInfo &input,
	QString *error)
{
	mScales.clear();

	const auto inputGeometry = geometryOf(input);
	if (!inputGeometry.valid) {
		return fail(error, QStringLiteral("split DFL: invalid model input geometry"));
	}

	auto geometries = QVector<TensorGeometry> {};
	geometries.reserve(outputs.size());
	for (const auto &output : outputs) {
		geometries.append(geometryOf(output));
	}

	auto index = 0;
	while (index < outputs.size()) {
		const auto &dflGeometry = geometries[index];
		if (!dflGeometry.valid || dflGeometry.channels != dflChannels) {
			return fail(error,
				QStringLiteral("split DFL: expected DFL tensor at output index %1").arg(index));
		}

		const auto dflOutput = index;
		++index;

		if (index >= outputs.size() || !geometries[index].valid || !sameGrid(geometries[index], dflGeometry)
			|| geometries[index].channels != mClassCount) {
			return fail(error, QStringLiteral("split DFL: expected class tensor with %1 channels "
							  "after output %2")
						   .arg(mClassCount)
						   .arg(dflOutput));
		}

		const auto classOutput = index;
		++index;

		if (index < outputs.size() && geometries[index].valid && sameGrid(geometries[index], dflGeometry)
			&& geometries[index].channels == 1) {
			++index;
		}

		if (inputGeometry.width % dflGeometry.width != 0 || inputGeometry.height % dflGeometry.height != 0) {
			return fail(error, QStringLiteral("split DFL: grid size does not divide model input"));
		}

		auto scale = Scale {};
		scale.dflOutput = dflOutput;
		scale.classOutput = classOutput;
		scale.width = dflGeometry.width;
		scale.height = dflGeometry.height;
		scale.strideX = static_cast<float>(inputGeometry.width) / static_cast<float>(dflGeometry.width);
		scale.strideY = static_cast<float>(inputGeometry.height) / static_cast<float>(dflGeometry.height);
		scale.dflLayout = outputs[dflOutput].layout;
		scale.classLayout = outputs[classOutput].layout;
		mScales.append(scale);
	}

	if (mScales.size() < minimumScaleCount) {
		return fail(error, QStringLiteral("split DFL: expected at least %1 scales, found %2")
					   .arg(minimumScaleCount)
					   .arg(mScales.size()));
	}

	std::sort(mScales.begin(), mScales.end(), [](const Scale &left, const Scale &right) {
		return left.width * left.height > right.width * right.height;
	});

	return true;
}

bool SplitDflDecoder::decode(const QVector<trikHal::RknnOutputView> &outputs, DetectionList &out, QString *error)
{
	out.clear();
	mCandidates.clear();

	if (mScales.isEmpty() || mClassCount <= 0) {
		return fail(error, QStringLiteral("split DFL: decoder is not configured"));
	}

	const auto inputGeometry = geometryOf(mInput);
	if (!inputGeometry.valid) {
		return fail(error, QStringLiteral("split DFL: invalid model input geometry"));
	}

	for (const auto &scale : mScales) {
		if (!decodeScale(scale, outputs, error)) {
			return false;
		}
	}

	finalizeDetections(inputGeometry.width, inputGeometry.height, out);
	return true;
}

bool SplitDflDecoder::decodeScale(const Scale &scale, const QVector<trikHal::RknnOutputView> &outputs, QString *error)
{
	const auto *dflView = findView(outputs, scale.dflOutput);
	const auto *classView = findView(outputs, scale.classOutput);
	if (!dflView || !dflView->data || !classView || !classView->data) {
		return fail(error, QStringLiteral("split DFL: missing output view"));
	}

	const auto expectedDfl = static_cast<std::size_t>(dflChannels) * scale.width * scale.height;
	const auto expectedClass = static_cast<std::size_t>(mClassCount) * scale.width * scale.height;
	if (dflView->count < expectedDfl || classView->count < expectedClass) {
		return fail(error, QStringLiteral("split DFL: output view is too small"));
	}

	const auto *dfl = static_cast<const float *>(dflView->data);
	const auto *classes = static_cast<const float *>(classView->data);
	const auto cellCount = scale.width * scale.height;

	mBestScores.resize(cellCount);

	const auto nchw = scale.classLayout == trikHal::RknnLayout::Nchw;
	if (nchw) {
		// Pass 1: best score per cell, no index bookkeeping. NCHW planes are
		// contiguous H*W blocks, so each plane is scanned sequentially and the
		// per-channel max is folded in with vectorized loads. This is the hot
		// loop: no branches, no index tracking.
		std::copy(classes, classes + cellCount, mBestScores.begin());
		for (auto channel = 1; channel < mClassCount; ++channel) {
			const auto *plane = classes + static_cast<std::size_t>(channel) * cellCount;
			maxInto(mBestScores.data(), plane, cellCount);
		}
	} else {
		for (auto y = 0; y < scale.height; ++y) {
			for (auto x = 0; x < scale.width; ++x) {
				const auto result = bestClassAt(classes, scale.classLayout, mClassCount, scale.width,
					scale.height, x, y);
				mBestScores[y * scale.width + x] = result.confidence;
			}
		}
	}

	// Pass 2: only cells above threshold pay for the class index and DFL box.
	// The index is recomputed only here, with the same tie-breaking as before.
	const auto *bestScores = mBestScores.constData();
	for (auto y = 0; y < scale.height; ++y) {
		for (auto x = 0; x < scale.width; ++x) {
			const auto cell = y * scale.width + x;
			if (bestScores[cell] < mConfig.confidenceThreshold) {
				continue;
			}

			const auto classIndex = nchw ? argmaxNchw(classes, mClassCount, cellCount, cell)
			                             : bestClassAt(classes, scale.classLayout, mClassCount, scale.width,
							       scale.height, x, y)
			                                        .classIndex;
			const auto distances = dflDistancesAt(dfl, scale.dflLayout, scale.width, scale.height, x, y);

			auto detection = Detection {};
			detection.classIndex = classIndex;
			detection.confidence = bestScores[cell];
			detection.box = boxFromCell(distances, x, y, scale.strideX, scale.strideY);
			mCandidates.append(detection);
		}
	}

	return true;
}

void SplitDflDecoder::finalizeDetections(int inputWidth, int inputHeight, DetectionList &out)
{
	selectDetections(mCandidates, mConfig, inputWidth, inputHeight, out);
}
