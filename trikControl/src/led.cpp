/* Copyright 2013 - 2015 Yurii Litvinov and CyberTech Labs Ltd.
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

#include "led.h"

#include <trikKernel/configurer.h>
#include <trikHal/hardwareAbstractionInterface.h>

#include <QsLog.h>

using namespace trikControl;

// NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init) — initialized via .reset() below, QScopedPointer FP
Led::Led(const trikKernel::Configurer &configurer, const trikHal::HardwareAbstractionInterface &hardwareAbstraction)
	: mRedDeviceFile(nullptr)
	, mGreenDeviceFile(nullptr)
	, mState("Led")
{
	mRedDeviceFile.reset(hardwareAbstraction.createOutputDeviceFile(configurer.attributeByDevice("led", "red")));
	mGreenDeviceFile.reset(hardwareAbstraction.createOutputDeviceFile(configurer.attributeByDevice("led", "green")));

	if (!mRedDeviceFile->open()) {
		mState.fail();
	}

	if (!mGreenDeviceFile->open()) {
		mState.fail();
	}

	mState.ready();
}

// NOLINTNEXTLINE(modernize-use-equals-default)
	// clang-tidy 17 FP: flags ~dtor as =default-able, but OutputDeviceFileInterface dtor is =default — doesn't close().
// Remove NOLINT when interface dtor calls close() or when Qt ≥7.
// NOLINTNEXTLINE(modernize-use-equals-default)
Led::~Led()
{
	mRedDeviceFile->close();
	mGreenDeviceFile->close();
}

Led::Status Led::status() const
{
	return mState.status();
}

void Led::red()
{
	if (mState.isReady()) {
		mRedDeviceFile->write(QStringLiteral("1"));
		mGreenDeviceFile->write(QStringLiteral("0"));
	}
}

void Led::green()
{
	if (mState.isReady()) {
		mRedDeviceFile->write(QStringLiteral("0"));
		mGreenDeviceFile->write(QStringLiteral("1"));
	}
}

void Led::orange()
{
	if (mState.isReady()) {
		mRedDeviceFile->write(QStringLiteral("1"));
		mGreenDeviceFile->write(QStringLiteral("1"));
	}
}

void Led::off()
{
	if (mState.isReady()) {
		mRedDeviceFile->write(QStringLiteral("0"));
		mGreenDeviceFile->write(QStringLiteral("0"));
	}
}
