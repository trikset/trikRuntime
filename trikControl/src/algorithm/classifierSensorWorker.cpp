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

#include "classifierSensorWorker.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

#include <QtCore/QMutexLocker>
#include <QtCore/QPointF>
#include <QtCore/QRectF>
#include <QtCore/QVariantMap>

#include <QtGui/QBrush>
#include <QtGui/QColor>
#include <QtGui/QFont>
#include <QtGui/QFontMetricsF>
#include <QtGui/QPainterPath>
#include <QtGui/QPen>

#include <QsLog.h>

#include "npuUtils.h"

using namespace trikControl;

namespace {

/// Range of valid probability values.
constexpr float probabilityMin = 0.0f;
constexpr float probabilityMax = 1.0f;
/// Tolerance around [probabilityMin, probabilityMax] for already-normalized outputs.
constexpr float probabilityRangeTolerance = 0.001f;
/// Accepted sum range for outputs that already are a probability distribution.
constexpr double probabilitySumMin = 0.5;
constexpr double probabilitySumMax = 1.5;

/// Minimum interval between rebuilding the label overlay.
constexpr qint64 overlayRefreshIntervalMs = 1000;
/// Overlay layout constants relative to the preview frame size.
constexpr int overlayMarginMinPx = 3;
constexpr int overlayMarginHeightDivisor = 40;
constexpr int overlayFontMinPx = 10;
constexpr int overlayFontHeightDivisor = 16;
constexpr int overlayFontMaxPx = 28;
constexpr double overlayLineSpacingFactor = 1.15;
constexpr int overlayTextPaddingMinPx = 2;
constexpr int overlayTextPaddingFontDivisor = 4;
constexpr int overlayBackgroundAlpha = 150;
constexpr int overlayTextAlpha = 235;
constexpr int overlayItemCount = 2;

qint64 steadyClockMs()
{
	using Clock = std::chrono::steady_clock;
	return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

} // namespace

ClassifierSensorWorker::ClassifierSensorWorker(QSharedPointer<CameraManager> camera, QString port,
	trikHal::HardwareAbstractionInterface &hal, std::shared_ptr<VideoPreviewSink> previewSink,
	int previewBufferCount, QObject *parent)
	: NpuAlgorithmWorker(std::move(camera), std::move(port), hal, std::move(previewSink), previewBufferCount,
		  parent)
{
}

bool ClassifierSensorWorker::loadClassifier(const QString &modelPath, const QString &labelsPath)
{
	const auto resolvedModel = npu::resolveMediaPath(modelPath);
	if (!loadModel(resolvedModel)) {
		QLOG_ERROR() << "ClassifierSensorWorker: failed to load model" << resolvedModel;
		return false;
	}

	mLabels = npu::loadLabels(resolvedModel, labelsPath, "ClassifierSensorWorker");

	QMutexLocker locker(&mResultLock);
	mScores.clear();
	mBestIndex = -1;
	mLabelMismatchWarned = false;
	return true;
}

void ClassifierSensorWorker::processOutputs(const QVector<trikHal::RknnOutputView> &outputs)
{
	if (outputs.isEmpty()) {
		return;
	}

	const auto &view = outputs.first();
	if (!view.data || view.count == 0) {
		return;
	}

	const auto *raw = static_cast<const float *>(view.data);
	const auto count = static_cast<int>(view.count);
	auto scores = QVector<float>(count);
	std::copy(raw, raw + count, scores.begin());

	// Classification models output either probabilities or logits. Detect the
	// former by range/sum and apply a numerically stable softmax otherwise.
	auto sum = 0.0;
	auto looksLikeProbabilities = true;
	for (const auto value : scores) {
		if (value < probabilityMin - probabilityRangeTolerance
			|| value > probabilityMax + probabilityRangeTolerance) {
			looksLikeProbabilities = false;
		}
		sum += value;
	}

	if (!looksLikeProbabilities || sum < probabilitySumMin || sum > probabilitySumMax) {
		const auto maxIt = std::max_element(scores.cbegin(), scores.cend());
		const auto maxValue = maxIt != scores.cend() ? *maxIt : 0.0f;
		auto expSum = 0.0;
		for (auto &value : scores) {
			value = static_cast<float>(std::exp(static_cast<double>(value) - maxValue));
			expSum += value;
		}
		if (expSum > 0.0) {
			for (auto &value : scores) {
				value = static_cast<float>(value / expSum);
			}
		}
	}

	QMutexLocker locker(&mResultLock);
	if (!mLabelMismatchWarned && !mLabels.isEmpty() && mLabels.size() != count) {
		QLOG_WARN() << "ClassifierSensorWorker: labels count" << mLabels.size()
			    << "does not match model classes" << count;
		mLabelMismatchWarned = true;
	}
	mScores = std::move(scores);
	mBestIndex = static_cast<int>(std::max_element(mScores.cbegin(), mScores.cend()) - mScores.cbegin());
}

QString ClassifierSensorWorker::label() const
{
	QMutexLocker locker(&mResultLock);
	return mBestIndex < 0 ? QString() : npu::labelFor(mLabels, mBestIndex);
}

int ClassifierSensorWorker::confidence() const
{
	QMutexLocker locker(&mResultLock);
	return mBestIndex < 0 ? 0 : npu::confidencePercent(mScores[mBestIndex]);
}

int ClassifierSensorWorker::classIndex() const
{
	QMutexLocker locker(&mResultLock);
	return mBestIndex;
}

QVariantList ClassifierSensorWorker::top(int k) const
{
	if (k <= 0) {
		return {};
	}

	auto entries = QVector<ScoredClass> {};
	computeTopK(k, entries);

	auto result = QVariantList {};
	result.reserve(entries.size());
	for (const auto &entry : qAsConst(entries)) {
		auto item = QVariantMap {};
		item.insert(QStringLiteral("label"), npu::labelFor(mLabels, entry.second));
		item.insert(QStringLiteral("confidence"), npu::confidencePercent(entry.first));
		item.insert(QStringLiteral("index"), entry.second);
		result.append(item);
	}
	return result;
}

void ClassifierSensorWorker::showLabels(int k)
{
	mOverlayK.store(k > 0 ? k : 0);
}

void ClassifierSensorWorker::hideLabels()
{
	mOverlayK.store(0);
}

void ClassifierSensorWorker::computeTopK(int k, QVector<ScoredClass> &out) const
{
	out.clear();
	if (k <= 0) {
		return;
	}

	QMutexLocker locker(&mResultLock);
	const auto size = mScores.size();
	const auto count = std::min(k, size);
	if (count <= 0) {
		return;
	}

	// Reserve once; clear() keeps the capacity, so steady-state calls allocate
	// nothing. A min-heap keeps the k largest while scanning every score.
	out.reserve(count);
	const auto *data = mScores.constData();
	const auto byScore = [](ScoredClass left, ScoredClass right) { return left > right; };
	for (int i = 0; i < size; ++i) {
		const ScoredClass entry {data[i], i};
		if (out.size() < count) {
			out.append(entry);
			std::push_heap(out.begin(), out.end(), byScore);
		} else if (entry > out.first()) {
			std::pop_heap(out.begin(), out.end(), byScore);
			out.last() = entry;
			std::push_heap(out.begin(), out.end(), byScore);
		}
	}

	std::sort(out.begin(), out.end(), [](ScoredClass left, ScoredClass right) { return left.first > right.first; });
}

OverlayResult ClassifierSensorWorker::clearOverlay()
{
	mOverlayShown.clear();
	mOverlayLastK = -1;
	auto cleared = OverlayResult {};
	cleared.generation = ++mOverlayGeneration;
	mOverlayCache = cleared;
	return cleared;
}

bool ClassifierSensorWorker::overlayContentMatches() const
{
	if (mOverlayShown.size() != mOverlayEntries.size()) {
		return false;
	}

	for (int i = 0; i < mOverlayEntries.size(); ++i) {
		const auto index = mOverlayEntries.at(i).second;
		const auto percent = npu::confidencePercent(mOverlayEntries.at(i).first);
		if (mOverlayShown.at(i).first != index || mOverlayShown.at(i).second != percent) {
			return false;
		}
	}
	return true;
}

OverlayResult ClassifierSensorWorker::buildOverlay(QSize previewSize)
{
	const auto wanted = mOverlayK.load();
	if (wanted <= 0) {
		// Overlay is disabled. If it is already absent, keep returning the cached
		// empty result; otherwise publish one clearing frame.
		if (mOverlayShown.isEmpty()) {
			return mOverlayCache;
		}
		return clearOverlay();
	}

	if (previewSize.isEmpty()) {
		return mOverlayCache;
	}

	const auto wasVisible = !mOverlayShown.isEmpty();

	// A human cannot read a label list refreshed at video rate, so the overlay is
	// rebuilt at most once per second. Between refreshes the cached overlay is
	// reused; the top-k is sampled fresh at each refresh.
	const auto nowMs = steadyClockMs();
	const auto due =
		!wasVisible || wanted != mOverlayLastK || (nowMs - mOverlayLastRefreshMs) >= overlayRefreshIntervalMs;
	if (!due) {
		return mOverlayCache;
	}

	mOverlayLastK = wanted;
	mOverlayLastRefreshMs = nowMs;
	computeTopK(wanted, mOverlayEntries);

	if (mOverlayEntries.isEmpty()) {
		return mOverlayCache;
	}

	// No strings or glyph paths are built while the visible content stays the
	// same.
	if (overlayContentMatches()) {
		return mOverlayCache;
	}

	QStringList lines;
	lines.reserve(mOverlayEntries.size());
	for (const auto &entry : qAsConst(mOverlayEntries)) {
		lines.append(npu::labelFor(mLabels, entry.second) + QLatin1Char(' ')
			     + QString::number(npu::confidencePercent(entry.first)) + QLatin1Char('%'));
	}

	const auto width = previewSize.width();
	const auto height = previewSize.height();
	const auto margin = qMax(overlayMarginMinPx, height / overlayMarginHeightDivisor);
	const auto fontPixels = qBound(overlayFontMinPx, height / overlayFontHeightDivisor, overlayFontMaxPx);

	auto font = QFont {};
	font.setPixelSize(fontPixels);

	const QFontMetricsF metrics(font);
	const auto lineSpacing = static_cast<int>(std::ceil(metrics.height() * overlayLineSpacingFactor));
	const auto availableWidth = static_cast<qreal>(qMax(1, width - 2 * margin));
	const auto maxLines = qMax(1, (height - 2 * margin) / qMax(1, lineSpacing));

	auto textPath = QPainterPath {};
	auto baseline = static_cast<qreal>(margin + metrics.ascent());
	for (int i = 0; i < lines.size() && i < maxLines; ++i) {
		const auto elided = metrics.elidedText(lines.at(i), Qt::ElideRight, availableWidth);
		textPath.addText(QPointF(margin, baseline), font, elided);
		baseline += lineSpacing;
	}

	if (textPath.isEmpty()) {
		return mOverlayCache;
	}

	const auto pad = qMax(overlayTextPaddingMinPx, fontPixels / overlayTextPaddingFontDivisor);
	const auto frameRect = QRectF(0, 0, width, height);
	const auto backgroundRect = textPath.boundingRect().adjusted(-pad, -pad, pad, pad).intersected(frameRect);

	auto result = OverlayResult {};
	result.overlay.reserve(overlayItemCount);

	auto background = PreviewOverlayPath {};
	background.path.addRoundedRect(backgroundRect, pad, pad);
	background.pen = QPen(Qt::NoPen);
	auto backgroundColor = QColor(Qt::black);
	backgroundColor.setAlpha(overlayBackgroundAlpha);
	background.brush = QBrush(backgroundColor);
	result.overlay.append(background);

	auto text = PreviewOverlayPath {};
	text.path = textPath;
	text.pen = QPen(Qt::NoPen);
	auto textColor = QColor(Qt::white);
	textColor.setAlpha(overlayTextAlpha);
	text.brush = QBrush(textColor);
	result.overlay.append(text);

	result.generation = ++mOverlayGeneration;

	// Remember what is now on screen so the next frames can skip rebuilding.
	mOverlayShown.resize(mOverlayEntries.size());
	for (int i = 0; i < mOverlayEntries.size(); ++i) {
		mOverlayShown[i] = {mOverlayEntries.at(i).second, npu::confidencePercent(mOverlayEntries.at(i).first)};
	}

	mOverlayCache = result;
	return result;
}
