/* Copyright 2013 - 2015 Matvey Bryksin, Yurii Litvinov and CyberTech Labs Ltd.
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

#include "vectorSensor.h"

#include <trikKernel/configurer.h>
#include <trikKernel/timeVal.h>
#include <QsLog.h>

using namespace trikControl;

VectorSensor::VectorSensor(const QString &deviceName, const trikKernel::Configurer &configurer
	                       , const trikHal::HardwareAbstractionInterface &hardwareAbstraction
	                       , const QString &port)
	: mState(deviceName)
{
	qRegisterMetaType<trikKernel::TimeVal>("trikKernel::TimeVal");

	if (!mState.isFailed()) {
	    mIIOFile.reset(hardwareAbstraction.createIIOFile(configurer.attributeByPort(port, "deviceFile"),
	                                               configurer.attributeByPort(port, "scanType")));
	    if (!mIIOFile.data()->open()) {
			QLOG_ERROR() << "Accelerometer init failed";
	        mState.fail();
	        return;
	    }
	    connect(mIIOFile.data(), &trikHal::IIOFileInterface::newData, this, &VectorSensor::newData);
	    connect(mIIOFile.data(), &trikHal::IIOFileInterface::newData
	            , this, [this](QVector<int> reading, const trikKernel::TimeVal &eventTime){
	                Q_UNUSED(eventTime);
	                // Possible performance issues due to locks, otherwise it works.
	                // Faults with concurrent reader/writer across threads — see commit message for details.
	                QWriteLocker locker(&mResultLock);
	                mResult = std::move(reading);
	            });

	    QLOG_INFO() << "Starting VectorSensor";
	    mState.ready();
	}
}

// NOLINTNEXTLINE(modernize-use-equals-default)
	// clang-tidy 17: modernize-use-equals-default — incorrectly flags as trivial.
	// QThread::~QThread() does NOT call quit()+wait(), it aborts the thread.
	// Remove NOLINT when QThread dtor guarantees clean shutdown without explicit quit/wait.
	// NOLINTNEXTLINE(modernize-use-equals-default)
VectorSensor::~VectorSensor()
{
	mWorkerThread.quit();
	mWorkerThread.wait();
}

VectorSensor::Status VectorSensor::status() const
{
	return mState.status();
}

QVector<int> VectorSensor::read() const
{
	// Possible performance issues
	QReadLocker locker(&mResultLock);
	return mResult;
}
