/* Copyright 2024 Daniel Chehade.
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

#include "accelerometerMock.h"
#include <QRandomGenerator>
using namespace trikControl;
namespace trikGui {
AccelerometerMock::AccelerometerMock(QObject *parent)
{
	setParent(parent);
}
QVector<int> AccelerometerMock::read() const
{
	auto *rng = QRandomGenerator::global();
	int x = rng->bounded(2000) - 1000;
	int y = rng->bounded(2000) - 1000;
	int z = rng->bounded(2000) - 1000;
	return {x, y, z};
}
trikControl::DeviceInterface::Status AccelerometerMock::status() const
{
	return trikControl::DeviceInterface::Status::ready;
}
} // namespace trikGui
