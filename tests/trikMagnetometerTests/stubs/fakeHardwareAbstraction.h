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

#include "stubHardwareAbstraction.h"

namespace tests {

class FakeIio;

/// Hardware abstraction that injects FakeIio into the sensor under test.
/// The created IIO device is owned by the sensor, so iio() is valid only
/// while that sensor is alive.
class FakeHardwareAbstraction : public trikHal::stub::StubHardwareAbstraction
{
public:
	[[nodiscard]] trikHal::IIOFileInterface *createIIOFile(const QString &fileName) const override;

	/// Returns the last created IIO device; ownership stays with the sensor.
	[[nodiscard]] FakeIio *iio() const;

private:
	mutable FakeIio *mIio = nullptr;
};

}
