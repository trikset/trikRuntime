/* Copyright 2026 CyberTech Labs Ltd.
 * SPDX-License-Identifier: Apache-2.0 */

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

	bool startStreaming() override { ++mState.starts; return true; }
	void stopStreaming() override { ++mState.stops; }
	void close() override { ++mState.closes; }
	void release(uint32_t slot) override { mState.returnedSlots.append(slot); }

	void capture(uint32_t slot) { Q_EMIT frameReady(slot, &mPixel, sizeof(mPixel)); }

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
