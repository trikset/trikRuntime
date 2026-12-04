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

#include "detectionDecoderFactory.h"

#include "splitDflDecoder.h"

using namespace trikControl;

namespace {

std::unique_ptr<DetectionDecoder> createSplitDfl(const QVector<trikHal::RknnTensorInfo> &outputs,
	const trikHal::RknnTensorInfo &input, int classCount, const DetectionConfig &config, QString *error)
{
	auto decoder = std::make_unique<SplitDflDecoder>();
	if (!decoder->setup(outputs, input, classCount, config, error)) {
		return nullptr;
	}
	return decoder;
}

} // namespace

std::unique_ptr<DetectionDecoder> trikControl::createDetectionDecoder(const QVector<trikHal::RknnTensorInfo> &outputs,
	const trikHal::RknnTensorInfo &input, int classCount, const DetectionConfig &config,
	DetectionModelFormat format, QString *error)
{
	if (error) {
		error->clear();
	}

	switch (format) {
	case DetectionModelFormat::SplitDfl:
		return createSplitDfl(outputs, input, classCount, config, error);
	}

	if (error) {
		*error = QStringLiteral("unsupported detection model format");
	}
	return nullptr;
}
