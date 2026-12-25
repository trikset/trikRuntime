/* Copyright 2015 CyberTech Labs Ltd.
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

#include "deviceState.h"
#include "peripheryCommunicatorInterface.h"

namespace trikHal {
class UsbDeviceInterface;
}

namespace trikControl {

/// Sends and reads MSP commands through an owned MSP USB transport.
class MspUsbCommunicator : public PeripheryCommunicatorInterface
{
public:
	/// Opens the MSP USB connection immediately and records its status.
	/// @param usb Non-null MSP USB transport; ownership is transferred.
	explicit MspUsbCommunicator(std::unique_ptr<trikHal::UsbDeviceInterface> usb);

	~MspUsbCommunicator() override;

	/// Send data to current device, if it is connected.
	int send(const QByteArray &data) override;

	/// Reads the result for a raw MSP command over USB.
	int read(const QByteArray &data) override;

	[[nodiscard]] Status status() const override;

private:
	void disconnect();

	QMutex mLock;
	std::unique_ptr<trikHal::UsbDeviceInterface> mUsb;
	DeviceState mState;
};

}
