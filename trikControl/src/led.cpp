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

Led::Led(const trikKernel::Configurer &configurer, const trikHal::HardwareAbstractionInterface &hardwareAbstraction)
	: mRedDeviceFile(hardwareAbstraction.createOutputDeviceFile(configurer.attributeByDevice("led", "red")))
	, mGreenDeviceFile(hardwareAbstraction.createOutputDeviceFile(configurer.attributeByDevice("led", "green")))
	, mState("Led")
{
	if (!mRedDeviceFile->open()) {
		mState.fail();
	}

	if (!mGreenDeviceFile->open()) {
		mState.fail();
	}

	mState.ready();
}

// NOLINTNEXTLINE(modernize-use-equals-default)
	// clang-tidy 17: modernize-use-equals-default — incorrectly flags as trivial.
	// OutputDeviceFileInterface::~dtor() is =default — does NOT call close().
	// These close() calls are NOT redundant; without them the file handle stays open.
	// Remove NOLINT when OutputDeviceFileInterface dtor guarantees close().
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
