/* Copyright 2018 Ivan Tyulyandin and CyberTech Labs Ltd.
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

#include "qtCameraImplementation.h"
#include "cameraDeviceInterface.h"
#include <QtCore/QScopedPointer>
#include <QtCore/QTimer>
#include <QtCore/QEventLoop>
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
#include <QtMultimedia/QCamera>
#include <QtMultimedia/QCameraImageCapture>
#include <QtMultimedia/QCameraInfo>
#endif

#include <QsLog.h>

using namespace trikControl;

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
QtCameraImplementation::QtCameraImplementation(const QString & port)
{
	QLOG_INFO() << "Available cameras:" << QCameraInfo::availableCameras().count();
	for (auto & cameraInfo : QCameraInfo::availableCameras()) {
		if (cameraInfo.deviceName() == port) {
				decltype(mCamera) tmp(new QCamera(cameraInfo));
				tmp.swap(mCamera);
				break;
		}
	}

	if (!mCamera) {
		QLOG_ERROR() << "Failed to initialize camera for " << port
				<< " from available cameras" << QCameraInfo::availableCameras();
	}
}

QVector<uint8_t> QtCameraImplementation::getPhoto()
{
	if(!mCamera)
		return {};

	QScopedPointer<QCameraImageCapture> imageCapture (new QCameraImageCapture(mCamera.data()));

	imageCapture->setCaptureDestination(QCameraImageCapture::CaptureToBuffer);

	const auto & formats = imageCapture->supportedBufferFormats();
	QLOG_INFO() << "Supported buffer formats: " << formats;

	auto camera = mCamera.data();
	QVector<uint8_t> imageByteVector;
	QTimer watchdog;
	QEventLoop eventLoop;

	QObject::connect(imageCapture.data(), &QCameraImageCapture::readyForCaptureChanged
		, &eventLoop, [this, &imageCapture, camera](bool ready) {
			if (ready) {
				camera->searchAndLock();
				imageCapture->capture(getTempDir().filePath("photo.jpg"));
				camera->unlock();
			}
		}
	);

	QObject::connect(imageCapture.data(), &QCameraImageCapture::imageCaptured
			, &eventLoop, [&imageByteVector] (int, const QImage &imgOrig) {
				imageByteVector = CameraDeviceInterface::qImageToQVector(imgOrig);
			}
	);

	mCamera->setCaptureMode(QCamera::CaptureStillImage);
	mCamera->start();

	watchdog.setInterval(1000);
	watchdog.setSingleShot(true);
	QObject::connect(&watchdog, &QTimer::timeout, &eventLoop, &QEventLoop::quit);
	QObject::connect(imageCapture.data(), &QCameraImageCapture::imageAvailable
			, &eventLoop, [&eventLoop](int, const QVideoFrame &) {
				eventLoop.quit();
			}
		);

	eventLoop.exec();
	watchdog.stop();

	return imageByteVector;
}
#else // Qt6 — camera API not yet ported
QtCameraImplementation::QtCameraImplementation(const QString &)
{
	QLOG_ERROR() << "QtCameraImplementation not available in Qt6";
}

QVector<uint8_t> QtCameraImplementation::getPhoto()
{
	QLOG_WARN() << "QtCameraImplementation::getPhoto() not implemented in Qt6";
	return {};
}
#endif
