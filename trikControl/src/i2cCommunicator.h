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

#include <memory>

#include <QtCore/QMutex>
#include <QtCore/QString>

#include "i2cCommunicatorInterface.h"
#include "deviceState.h"

namespace trikKernel {
class Configurer;
}

namespace trikHal {
class PeripheryI2cInterface;
}

namespace trikControl {

/// Serializes access to an I2C device. A borrowed HAL transport must outlive the communicator.
class I2cCommunicator : public I2cCommunicatorInterface
{
public:
	/// Opens the periphery device from the I2C configuration using a borrowed transport.
	I2cCommunicator(const trikKernel::Configurer &configurer, trikHal::PeripheryI2cInterface &i2c);

	I2cCommunicator(const trikKernel::Configurer &configurer, trikHal::PeripheryI2cInterface &i2c, uint8_t bus,
		uint8_t deviceId);

	/// Connects to an explicit device path without consulting the config.
	I2cCommunicator(trikHal::PeripheryI2cInterface &i2c, const QString &devicePath, uint8_t deviceId);

	/// Opens the configured periphery device and takes ownership of the HAL transport.
	I2cCommunicator(const trikKernel::Configurer &configurer,
		std::unique_ptr<trikHal::PeripheryI2cInterface> ownedI2c);

	~I2cCommunicator() override;

	int send(const QByteArray &data) override;
	int read(const QByteArray &data) override;

	/// Reads raw bytes via I2C (used by I2cDevice).
	QVector<uint8_t> readX(const QByteArray &data) override;

	[[nodiscard]] Status status() const override;

private:
	/// Opens the configured periphery device and updates the connection state.
	void connectConfigured(const trikKernel::Configurer &configurer);
	void disconnect();

	QMutex mLock;
	trikHal::PeripheryI2cInterface *mI2c;
	std::unique_ptr<trikHal::PeripheryI2cInterface> mOwnedI2c;
	DeviceState mState;
};

}
