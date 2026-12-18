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

#include "classifierSensor.h"

#include <trikHal/hardwareAbstractionInterface.h>

#include "algorithm/classifierSensorWorker.h"
#include "cameraManager.h"

using namespace trikControl;

ClassifierSensor::ClassifierSensor(const QString &port, const QSharedPointer<CameraManager> &cameraManager,
	trikHal::HardwareAbstractionInterface &hardware, const std::shared_ptr<VideoPreviewSink> &previewSink,
	QObject *parent)
	: ClassifierSensorInterface(parent)
	, mController(port, "ClassifierSensor", "Classifier Sensor on " + port, cameraManager,
		  [&] { return std::make_unique<ClassifierSensorWorker>(cameraManager, port, hardware, previewSink); })
{
}

ClassifierSensor::~ClassifierSensor() = default;

ClassifierSensorWorker *ClassifierSensor::worker() const
{
	return dynamic_cast<ClassifierSensorWorker *>(mController.worker());
}

ClassifierSensor::Status ClassifierSensor::status() const
{
	return mController.status();
}

bool ClassifierSensor::load(const QString &modelPath, const QString &labelsPath)
{
	return mController.loadModel([&](NpuAlgorithmWorker *worker) {
		return dynamic_cast<ClassifierSensorWorker *>(worker)->loadClassifier(modelPath, labelsPath);
	});
}

void ClassifierSensor::init(bool showOnDisplay)
{
	mController.init(showOnDisplay);
}

void ClassifierSensor::stop(int flags)
{
	mController.stop(flags);
	Q_EMIT stopped();
}

QString ClassifierSensor::label() const
{
	return worker() ? worker()->label() : QString();
}

int ClassifierSensor::confidence() const
{
	return worker() ? worker()->confidence() : 0;
}

int ClassifierSensor::classIndex() const
{
	return worker() ? worker()->classIndex() : -1;
}

QVariantList ClassifierSensor::top(int k) const
{
	return worker() ? worker()->top(k) : QVariantList {};
}

void ClassifierSensor::showLabels(int k)
{
	if (worker()) {
		worker()->showLabels(k);
	}
}

void ClassifierSensor::hideLabels()
{
	if (worker()) {
		worker()->hideLabels();
	}
}
