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

#include "detectionSensorWorker.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QMutexLocker>
#include <QtCore/QPointF>
#include <QtCore/QRectF>
#include <QtCore/QTextStream>
#include <QtCore/QVariantMap>

#include <QtGui/QBrush>
#include <QtGui/QColor>
#include <QtGui/QFont>
#include <QtGui/QFontMetricsF>
#include <QtGui/QPainterPath>
#include <QtGui/QPen>

#include <QsLog.h>
#include <trikKernel/paths.h>

#include "cameraManager.h"
#include "detection/detectionDecoderFactory.h"

using namespace trikControl;

namespace {

/// Converts a 0..1 confidence into percent.
int toPercent(float probability)
{
	const auto clamped = std::max(0.0f, std::min(1.0f, probability));
	return static_cast<int>(std::lround(static_cast<double>(clamped) * 100.0));
}

/// True when two detection lists describe the same visible boxes.
bool sameDetections(const DetectionList &left, const DetectionList &right)
{
	if (left.size() != right.size()) {
		return false;
	}

	for (auto i = 0; i < left.size(); ++i) {
		const auto &a = left.at(i);
		const auto &b = right.at(i);
		if (a.classIndex != b.classIndex || a.confidence != b.confidence || a.box != b.box) {
			return false;
		}
	}

	return true;
}

/// Extracts the image size from a 4D model input tensor.
QSize inputSize(const trikHal::RknnTensorInfo &info)
{
	if (info.dims.size() < 4) {
		return {};
	}

	if (info.layout == trikHal::RknnLayout::Nchw) {
		return {static_cast<int>(info.dims[3]), static_cast<int>(info.dims[2])};
	}

	return {static_cast<int>(info.dims[2]), static_cast<int>(info.dims[1])};
}

} // namespace

DetectionSensorWorker::DetectionSensorWorker(QSharedPointer<CameraManager> camera, QString port,
	trikHal::HardwareAbstractionInterface &hal, std::shared_ptr<VideoPreviewSink> previewSink,
	int previewBufferCount, QObject *parent)
	: NpuAlgorithmWorker(std::move(camera), std::move(port), hal, std::move(previewSink), previewBufferCount,
		  parent)
{
}

QString DetectionSensorWorker::resolvePath(const QString &path) const
{
	if (path.isEmpty()) {
		return path;
	}

	const QFileInfo info(path);
	if (info.exists()) {
		return info.absoluteFilePath();
	}

	if (info.isAbsolute()) {
		return info.absoluteFilePath();
	}

	const QFileInfo candidate(trikKernel::Paths::mediaPath() + path);
	if (candidate.exists()) {
		return candidate.absoluteFilePath();
	}

	return info.absoluteFilePath();
}

void DetectionSensorWorker::loadLabels(const QString &modelPath, const QString &labelsPath)
{
	mLabels.clear();

	QString path;
	if (labelsPath.isEmpty()) {
		path = resolvePath(QFileInfo(modelPath).dir().filePath(QStringLiteral("labels.txt")));
	} else {
		path = resolvePath(labelsPath);
	}

	QFile file(path);
	if (!file.exists()) {
		QLOG_WARN() << "DetectionSensorWorker: labels file not found:" << path;
		return;
	}

	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		QLOG_WARN() << "DetectionSensorWorker: cannot open labels file:" << path;
		return;
	}

	QTextStream stream(&file);
	while (!stream.atEnd()) {
		const auto line = stream.readLine().trimmed();
		if (!line.isEmpty()) {
			mLabels.append(line);
		}
	}

	QLOG_INFO() << "DetectionSensorWorker: loaded" << mLabels.size() << "labels from" << path;
}

QString DetectionSensorWorker::labelFor(int index) const
{
	if (index >= 0 && index < mLabels.size()) {
		return mLabels.at(index);
	}
	return QString::number(index);
}

bool DetectionSensorWorker::loadDetector(const QString &modelPath, const QString &labelsPath,
	DetectionModelFormat format, QString *error)
{
	mDecoder.reset();

	const auto resolvedModel = resolvePath(modelPath);

	auto localError = QString {};
	if (!loadModel(resolvedModel, &localError)) {
		if (error) {
			*error = localError;
		}
		return false;
	}

	loadLabels(resolvedModel, labelsPath);
	if (mLabels.isEmpty()) {
		if (error) {
			*error = QStringLiteral("labels file is empty or missing");
		}
		return false;
	}

	auto decoder = createDetectionDecoder(modelOutputs(), modelInput(), mLabels.size(), DetectionConfig {}, format,
		&localError);
	if (!decoder) {
		if (error) {
			*error = localError;
		}
		return false;
	}

	mDecoder = std::move(decoder);

	QMutexLocker locker(&mResultLock);
	mDetections.clear();
	mDecodeErrorLogged = false;

	mOverlayVisible = false;
	mOverlayDetections.clear();
	mOverlaySize = {};
	mOverlayCache = OverlayResult {};
	return true;
}

void DetectionSensorWorker::processOutputs(const QVector<trikHal::RknnOutputView> &outputs)
{
	if (!mDecoder) {
		return;
	}

	auto detections = DetectionList {};
	auto error = QString {};
	if (!mDecoder->decode(outputs, detections, &error)) {
		if (!mDecodeErrorLogged) {
			QLOG_WARN() << "DetectionSensorWorker: decode failed on" << mPort << ":" << error;
			mDecodeErrorLogged = true;
		}
		detections.clear();
	}

	QMutexLocker locker(&mResultLock);
	mDetections = std::move(detections);
}

DetectionList DetectionSensorWorker::snapshot() const
{
	QMutexLocker locker(&mResultLock);
	return mDetections;
}

QSize DetectionSensorWorker::modelInputSize() const
{
	return inputSize(modelInput());
}

QSize DetectionSensorWorker::sourceSize() const
{
	if (!mCamera || mPortId < 0) {
		return {};
	}

	const auto info = mCamera->info(mPortId);
	const auto width = info.actualWidth > 0 ? info.actualWidth : info.width;
	const auto height = info.actualHeight > 0 ? info.actualHeight : info.height;
	return {static_cast<int>(width), static_cast<int>(height)};
}

QVariantList DetectionSensorWorker::detections() const
{
	const auto modelSize = modelInputSize();
	auto frameSize = sourceSize();
	if (frameSize.isEmpty()) {
		frameSize = modelSize;
	}

	const auto all = snapshot();
	auto result = QVariantList {};
	result.reserve(all.size());

	const auto scaleX = modelSize.isEmpty() ? 1.0 : static_cast<qreal>(frameSize.width()) / modelSize.width();
	const auto scaleY = modelSize.isEmpty() ? 1.0 : static_cast<qreal>(frameSize.height()) / modelSize.height();

	for (const auto &detection : all) {
		const auto box = QRectF(detection.box.left() * scaleX, detection.box.top() * scaleY,
			detection.box.width() * scaleX, detection.box.height() * scaleY);

		auto item = QVariantMap {};
		item.insert(QStringLiteral("label"), labelFor(detection.classIndex));
		item.insert(QStringLiteral("index"), detection.classIndex);
		item.insert(QStringLiteral("confidence"), toPercent(detection.confidence));
		item.insert(QStringLiteral("x"), box.left());
		item.insert(QStringLiteral("y"), box.top());
		item.insert(QStringLiteral("width"), box.width());
		item.insert(QStringLiteral("height"), box.height());
		result.append(item);
	}

	return result;
}

int DetectionSensorWorker::objectCount() const
{
	QMutexLocker locker(&mResultLock);
	return mDetections.size();
}

void DetectionSensorWorker::showBoxes(bool show)
{
	mShowBoxes.store(show, std::memory_order_release);
}

void DetectionSensorWorker::hideBoxes()
{
	mShowBoxes.store(false, std::memory_order_release);
}

quint32 DetectionSensorWorker::nextOverlayGeneration()
{
	++mOverlayGeneration;
	if (mOverlayGeneration == 0) {
		mOverlayGeneration = 1;
	}
	return mOverlayGeneration;
}

OverlayResult DetectionSensorWorker::clearedOverlay()
{
	auto result = OverlayResult {};
	result.generation = nextOverlayGeneration();
	return result;
}

OverlayResult DetectionSensorWorker::buildOverlay(const QSize &previewSize)
{
	const auto show = mShowBoxes.load(std::memory_order_acquire);
	if (!show) {
		if (!mOverlayVisible) {
			return {};
		}

		mOverlayVisible = false;
		mOverlayDetections.clear();
		mOverlaySize = {};
		auto cleared = clearedOverlay();
		mOverlayCache = cleared;
		return cleared;
	}

	mOverlayVisible = true;

	const auto modelSize = modelInputSize();
	if (previewSize.isEmpty() || modelSize.isEmpty()) {
		mOverlayDetections.clear();
		mOverlaySize = {};
		auto cleared = clearedOverlay();
		mOverlayCache = cleared;
		return cleared;
	}

	const auto detections = snapshot();

	// Rebuild every preview frame, but only when the visible boxes actually
	// changed: this keeps the overlay in lockstep with the preview at frame
	// rate without re-uploading identical drawing commands.
	if (mOverlayGeneration != 0 && previewSize == mOverlaySize && sameDetections(detections, mOverlayDetections)) {
		return mOverlayCache;
	}

	mOverlaySize = previewSize;
	mOverlayDetections = detections;

	auto result = OverlayResult {};
	result.generation = nextOverlayGeneration();
	if (detections.isEmpty()) {
		mOverlayCache = result;
		return result;
	}

	const auto scaleX = static_cast<qreal>(previewSize.width()) / modelSize.width();
	const auto scaleY = static_cast<qreal>(previewSize.height()) / modelSize.height();

	auto font = QFont {};
	font.setPixelSize(qBound(10, previewSize.height() / 40, 24));
	const QFontMetricsF metrics(font);

	auto boxes = QPainterPath {};
	auto texts = QPainterPath {};
	for (const auto &detection : detections) {
		const auto box = QRectF(detection.box.left() * scaleX, detection.box.top() * scaleY,
			detection.box.width() * scaleX, detection.box.height() * scaleY);
		if (box.width() <= 0.0 || box.height() <= 0.0) {
			continue;
		}

		boxes.addRect(box);

		const auto line = labelFor(detection.classIndex) + QLatin1Char(' ')
		                  + QString::number(toPercent(detection.confidence)) + QLatin1Char('%');
		const auto textX = qBound(qreal(0), box.left(), qreal(previewSize.width() - 1));
		auto textY = box.top() - 3.0;
		if (textY < metrics.ascent()) {
			textY = box.top() + metrics.ascent() + 3.0;
		}
		textY = qBound(metrics.ascent(), textY, qreal(previewSize.height() - 1));

		const auto available = qMax(qreal(1), previewSize.width() - textX);
		texts.addText(QPointF(textX, textY), font, metrics.elidedText(line, Qt::ElideRight, available));
	}

	if (boxes.isEmpty() && texts.isEmpty()) {
		mOverlayCache = result;
		return result;
	}

	result.overlay.reserve(2);
	if (!boxes.isEmpty()) {
		auto path = PreviewOverlayPath {};
		path.path = boxes;
		auto pen = QPen(QColor(0, 255, 0));
		pen.setWidth(2);
		path.pen = pen;
		path.brush = QBrush(Qt::NoBrush);
		result.overlay.append(path);
	}

	if (!texts.isEmpty()) {
		auto path = PreviewOverlayPath {};
		path.path = texts;
		path.pen = QPen(Qt::NoPen);
		path.brush = QBrush(QColor(255, 255, 255));
		result.overlay.append(path);
	}

	mOverlayCache = result;
	return result;
}
