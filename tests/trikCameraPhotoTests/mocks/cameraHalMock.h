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

#include <QtCore/QVector>

#include "stubHardwareAbstraction.h"
#include "stubVideoDeviceFile.h"

namespace tests::camera {

struct CaptureState {
	int starts = 0;
	int stops = 0;
	int closes = 0;
	QVector<uint32_t> returnedSlots;
};

class CameraMock final : public trikHal::stub::StubVideoDeviceFile
{
public:
	CameraMock(const QString &path, CaptureState &state)
		: StubVideoDeviceFile(path)
		, mState(state)
	{
	}

	bool startStreaming() override
	{
		++mState.starts;
		return true;
	}
	void stopStreaming() override
	{
		++mState.stops;
	}
	void close() override
	{
		++mState.closes;
	}
	void release(uint32_t slot) override
	{
		mState.returnedSlots.append(slot);
	}

	void capture(uint32_t slot)
	{
		Q_EMIT frameReady(slot, &mPixel, sizeof(mPixel));
	}

private:
	CaptureState &mState;
	uint8_t mPixel = 42;
};

class CameraHalMock final : public trikHal::stub::StubHardwareAbstraction
{
public:
	trikHal::VideoDeviceFileInterface *createVideoDeviceFile(const QString &path, uint32_t, uint32_t, uint32_t,
		bool) const override
	{
		return camera = new CameraMock(path, state);
	}

	mutable CaptureState state;
	mutable CameraMock *camera = nullptr;
};

} // namespace tests::camera
