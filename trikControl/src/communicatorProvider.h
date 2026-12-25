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

#include <QtCore/QScopedPointer>

namespace trikHal {
class HardwareAbstractionInterface;
}

namespace trikKernel {
class Configurer;
}

namespace trikControl {

class PeripheryCommunicatorInterface;
class PeripheryDriverInterface;

/// Owns the shared periphery driver and its transports. The HAL must outlive the provider.
class CommunicatorProvider
{
public:
	CommunicatorProvider(const trikKernel::Configurer &configurer,
		trikHal::HardwareAbstractionInterface &hardwareAbstraction);

	~CommunicatorProvider();

	/// Returns a borrowed driver, or nullptr if the build has no periphery driver.
	[[nodiscard]] PeripheryDriverInterface *driver() const;

private:
	/// Connects the nRF USB transport when configured and available.
	void createUsbCommunicator(const trikKernel::Configurer &configurer,
		trikHal::HardwareAbstractionInterface &hardwareAbstraction);
	/// Opens the configured periphery I2C transport.
	void createI2cCommunicator(const trikKernel::Configurer &configurer,
		trikHal::HardwareAbstractionInterface &hardwareAbstraction);

	QScopedPointer<PeripheryCommunicatorInterface> mUsb;
	QScopedPointer<PeripheryCommunicatorInterface> mI2c;
	// The driver flushes pending commands on destruction and still needs its transports.
	QScopedPointer<PeripheryDriverInterface> mDriver;
};

} // namespace trikControl
