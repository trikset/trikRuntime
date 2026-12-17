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

#include "fakeIio.h"

#include <utility>

#include <trikKernel/timeVal.h>

using namespace tests;

FakeIio::FakeIio(QString fileName, QObject *parent)
	: mFileName(std::move(fileName))
{
	setParent(parent);
}

bool FakeIio::open()
{
	mOpened = true;
	return true;
}

bool FakeIio::close()
{
	mOpened = false;
	return true;
}

QString FakeIio::fileName() const
{
	return mFileName;
}

bool FakeIio::isOpened() const
{
	return mOpened;
}

QVector<trikHal::IIOChannelInfo> FakeIio::channels() const
{
	auto format = trikHal::IIOChannelFormat {};
	format.storageBits = 16;
	format.bigEndian = false;
	format.isSigned = true;
	format.shift = 0;

	QVector<trikHal::IIOChannelInfo> result; // clazy:exclude=missing-typeinfo
	const auto add = [&result, &format](trikHal::IIOAxis axis, int index) {
		auto info = trikHal::IIOChannelInfo {};
		info.id.type = trikHal::IIOChanType::Magn;
		info.id.axis = axis;
		info.index = index;
		info.format = format;
		result.append(info);
	};

	add(trikHal::IIOAxis::X, 0);
	add(trikHal::IIOAxis::Y, 1);
	add(trikHal::IIOAxis::Z, 2);
	return result;
}

int FakeIio::channelValueIndex(trikHal::IIOChanType type, trikHal::IIOAxis axis) const
{
	if (type != trikHal::IIOChanType::Magn) {
		return -1;
	}

	switch (axis) {
	case trikHal::IIOAxis::X:
		return 0;
	case trikHal::IIOAxis::Y:
		return 1;
	case trikHal::IIOAxis::Z:
		return 2;
	default:
		return -1;
	}
}

int FakeIio::recordBytes() const
{
	return 6;
}

bool FakeIio::hasTimestamp() const
{
	return false;
}

void FakeIio::emitSample(int x, int y, int z)
{
	trikHal::IIOSample sample;
	sample.values = QVector<int> {x, y, z};
	sample.time = trikKernel::TimeVal {0, 0};
	Q_EMIT newData(sample);
}
