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

#include <QtCore/QObject>
#include <QtCore/QVector>

#include <trikHal/iioFileInterface.h>

namespace tests {

/// Minimal IIO device exposing three magnetometer channels and synthetic
/// sample emission. The device is owned by the caller.
class FakeIio : public trikHal::IIOFileInterface // clazy:exclude=missing-qobject-macro
{
public:
	/// Constructor.
	/// @param fileName - device file name reported by the fake.
	/// @param parent - optional QObject parent.
	explicit FakeIio(QString fileName, QObject *parent = nullptr);

	bool open() override;
	bool close() override;
	[[nodiscard]] QString fileName() const override;
	[[nodiscard]] bool isOpened() const override;
	[[nodiscard]] QVector<trikHal::IIOChannelInfo> channels() const override;
	[[nodiscard]] int channelValueIndex(trikHal::IIOChanType type, trikHal::IIOAxis axis) const override;
	[[nodiscard]] int recordBytes() const override;
	[[nodiscard]] bool hasTimestamp() const override;

	/// Emits one synthetic sample to listeners of newData().
	void emitSample(int x, int y, int z);

private:
	QString mFileName;
	bool mOpened = false;
};

}
