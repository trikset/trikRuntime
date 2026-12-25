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

#include "communicatorProvider.h"

#include <memory>

#include <trikHal/hardwareAbstractionInterface.h>
#include <trikKernel/configurer.h>
#include <trikKernel/exceptions/malformedConfigException.h>
#include <QsLog.h>

#include "i2cCommunicator.h"
#include "nrfDriver.h"
#include "nrfUsbCommunicator.h"

using namespace trikControl;

CommunicatorProvider::CommunicatorProvider(const trikKernel::Configurer &configurer,
	trikHal::HardwareAbstractionInterface &hardwareAbstraction)
{
#ifdef TRIK_PERIPHERY_NRF
	createUsbCommunicator(configurer, hardwareAbstraction);
	createI2cCommunicator(configurer, hardwareAbstraction);
	mDriver.reset(new NrfDriver(mUsb.data(), mI2c.data(), nullptr));
#else
	Q_UNUSED(configurer)
	Q_UNUSED(hardwareAbstraction)
	QLOG_ERROR() << "CommunicatorProvider: periphery driver is not implemented for this module";
#endif
}

CommunicatorProvider::~CommunicatorProvider() = default;

#ifdef TRIK_PERIPHERY_NRF
void CommunicatorProvider::createUsbCommunicator(const trikKernel::Configurer &configurer,
	trikHal::HardwareAbstractionInterface &hardwareAbstraction)
{
	try {
		const auto telemetryPeriodStr =
			configurer.attributeByDevice(QStringLiteral("nrfUsb"), QStringLiteral("telemetryPeriodUs"));

		bool ok = false;
		const auto telemetryPeriodUs = telemetryPeriodStr.toUInt(&ok, 10);
		if (!ok) {
			QLOG_ERROR() << "CommunicatorProvider: invalid nrfUsb telemetryPeriodUs:" << telemetryPeriodStr;
			return;
		}

		std::unique_ptr<trikHal::UsbDeviceInterface> usb(hardwareAbstraction.createUsbDevice());
		if (!usb) {
			QLOG_ERROR() << "CommunicatorProvider: createUsbDevice() failed, is /dev/nrf0 present?";
			return;
		}

		auto nrf = std::make_unique<NrfUsbCommunicator>(std::move(usb), telemetryPeriodUs);
		if (!nrf->connect()) {
			return;
		}

		mUsb.reset(nrf.release());
		QLOG_INFO() << "CommunicatorProvider: using USB nRF communicator";
	} catch (const trikKernel::MalformedConfigException &e) {
		QLOG_INFO() << "CommunicatorProvider: nrfUsb is not configured, skipping:" << e.errorMessage();
	}
}

void CommunicatorProvider::createI2cCommunicator(const trikKernel::Configurer &configurer,
	trikHal::HardwareAbstractionInterface &hardwareAbstraction)
{
	try {
		mI2c.reset(new I2cCommunicator(configurer, hardwareAbstraction.peripheryI2c()));
	} catch (const trikKernel::MalformedConfigException &e) {
		QLOG_INFO() << "CommunicatorProvider: I2C periphery communicator is not configured:"
			    << e.errorMessage();
	}
}
#endif

PeripheryDriverInterface *CommunicatorProvider::driver() const
{
	return mDriver.data();
}
