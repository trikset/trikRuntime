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

#include "cameraDevice.h"

#include "qtCameraImplementation.h"
#include "v4l2CameraImplementation.h"
#include "imitationCameraImplementation.h"
#include "cameraManager.h"
#include <QsLog.h>
#include <trikKernel/configurer.h>
#include "configurerHelper.h"
#include <QEventLoop>
#include <QFutureInterface>
#include <QFutureWatcher>
#include <QObject>
#include <QThread>

namespace trikControl {

CameraDevice::CameraDevice(const QString &port, const QString &mediaPath, const trikKernel::Configurer &configurer,
	const QSharedPointer<CameraManager> &cameraManager)
{
	QString type = configurer.childAttributeByPort(port, "camera", "type");
	// The device file is owned by the CameraManager, keyed by port - no need
	// to read it from the config again.
	const QString src = cameraManager->deviceFile(port);

	if (type == "qtmultimedia") {
		decltype(mCameraImpl)(new QtCameraImplementation(src)).swap(mCameraImpl);
	} else if (type == "v4l2") {
#ifdef Q_OS_LINUX
		decltype(mCameraImpl)(new V4l2CameraImplementation(port, cameraManager)).swap(mCameraImpl);
#endif
	} else if (type == "file") {
		QStringList filters = configurer.childAttributeByPort(port, "camera", "filters").split(',');
		decltype(mCameraImpl)(new ImitationCameraImplementation(filters, mediaPath)).swap(mCameraImpl);
	}

	if (mCameraImpl) {
		mCameraImpl->setTempDir(mediaPath);
	} else {
		QLOG_ERROR() << "Failed to initialize camera device for " << src << ", falling back to imitation";
		decltype(mCameraImpl)(new ImitationCameraImplementation(QStringList({"*.jpg", "*.png"}), mediaPath))
			.swap(mCameraImpl);
		mCameraImpl->setTempDir(mediaPath);
	}

	// The capture (blocking V4L2 read + YUV->RGB + JPEG encode, or the async
	// QCamera flow) runs on a persistent worker thread so the caller's event
	// loop stays responsive.
	mCameraThread.reset(new QThread);
	mCameraThread->setObjectName("CameraDevice::getPhoto");
	mCameraWorker.reset(new QObject);
	mCameraWorker->setObjectName("CameraDevice::getPhotoWorker");
	mCameraWorker->moveToThread(mCameraThread.data());
	mCameraThread->start();
}

CameraDevice::~CameraDevice()
{
	if (mCameraThread) {
		mCameraThread->quit();
		mCameraThread->wait();
	}
	mCameraWorker.reset();
	mCameraThread.reset();
}

QVector<uint8_t> CameraDevice::getPhoto()
{
	if (!mCameraImpl) {
		return {};
	}
	QMutexLocker lock(&mCameraMutex);

	QFutureInterface<QVector<uint8_t>> capture;
	capture.reportStarted();
	const auto future = capture.future();
	QEventLoop loop;
	QFutureWatcher<QVector<uint8_t>> watcher;
	QObject::connect(&watcher, &QFutureWatcherBase::finished, &loop, &QEventLoop::quit);
	watcher.setFuture(future);

	// The worker owns its copy of the shared future state, never the caller's stack.
	if (!QMetaObject::invokeMethod(mCameraWorker.data(), [this, capture]() mutable {
			const auto photo = mCameraImpl->getPhoto();
			capture.reportResult(photo);
			capture.reportFinished();
		}, Qt::QueuedConnection)) {
		return {};
	}

	if (!future.isFinished()) {
		loop.exec();
	}
	return future.isFinished() ? future.result() : QVector<uint8_t>{};
}

CameraDevice::Status CameraDevice::status() const
{
	return CameraDevice::Status::ready;
}

}
