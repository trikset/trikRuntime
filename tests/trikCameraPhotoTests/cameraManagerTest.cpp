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

#include <gtest/gtest.h>

#include <QtCore/QMetaObject>
#include <trikKernel/configurer.h>

#include "src/cameraManager.h"
#include "mocks/cameraHalMock.h"

namespace {

using tests::camera::CaptureState;

class CameraManagerTest : public ::testing::Test
{
protected:
	void SetUp() override
	{
		const trikKernel::Configurer config("./test-system-config.xml", "./test-model-config.xml");
		mManager = QSharedPointer<trikControl::CameraManager>::create(config, mHal);
		mPortId = mManager->portId(mPort);
		ASSERT_GE(mPortId, 0);
		mManager->acquire(mPortId);
		ASSERT_EQ(snapshot().starts, 1);
	}

	bool capture(uint32_t slot)
	{
		return QMetaObject::invokeMethod(mManager.get(), [this, slot] { mHal.camera->capture(slot); },
			Qt::BlockingQueuedConnection);
	}

	CaptureState snapshot()
	{
		// A barrier on the camera thread drains previously posted start and QBUF calls.
		CaptureState state;
		EXPECT_TRUE(QMetaObject::invokeMethod(mManager.get(), [this, &state] { state = mHal.state; },
			Qt::BlockingQueuedConnection));
		return state;
	}

	const QString mPort = QStringLiteral("imitationCameraPort");
	tests::camera::CameraHalMock mHal;
	QSharedPointer<trikControl::CameraManager> mManager;
	int mPortId = -1;
};

// Two readers share one buffer; only the last release returns it to the driver.
TEST_F(CameraManagerTest, LatestIsReturnedWhenLastReaderReleasesIt)
{
	ASSERT_TRUE(capture(0));
	auto firstClient = mManager->getFrame(mPortId);
	auto secondClient = mManager->getFrame(mPortId);
	ASSERT_TRUE(firstClient.isValid());
	ASSERT_TRUE(secondClient.isValid());
	EXPECT_EQ(firstClient.sequence(), secondClient.sequence());

	firstClient.release();
	EXPECT_TRUE(snapshot().returnedSlots.isEmpty());

	secondClient.release();
	EXPECT_EQ(snapshot().returnedSlots, QVector<uint32_t> {0});
	EXPECT_FALSE(mManager->getFrame(mPortId).isValid());
}

// A newer frame replaces latest without returning the old buffer while it is still in use.
TEST_F(CameraManagerTest, ReplacingLatestDoesNotReturnAFrameStillInUse)
{
	ASSERT_TRUE(capture(0));
	auto oldFrame = mManager->getFrame(mPortId);
	ASSERT_TRUE(oldFrame.isValid());

	ASSERT_TRUE(capture(1));
	auto newFrame = mManager->getFrame(mPortId, oldFrame.sequence());
	ASSERT_TRUE(newFrame.isValid());
	EXPECT_EQ(newFrame.bufferIndex(), 1u);
	EXPECT_TRUE(snapshot().returnedSlots.isEmpty());

	oldFrame.release();
	EXPECT_EQ(snapshot().returnedSlots, QVector<uint32_t> {0});
	EXPECT_EQ(mManager->getFrame(mPortId).sequence(), newFrame.sequence());

	newFrame.release();
	const QVector<uint32_t> returned {0, 1};
	EXPECT_EQ(snapshot().returnedSlots, returned);
}

// Capture stops immediately, but restart waits until both old frames are released.
TEST_F(CameraManagerTest, RestartWaitsForAllFramesFromStoppedStream)
{
	ASSERT_TRUE(capture(0));
	auto firstOldFrame = mManager->getFrame(mPortId);
	ASSERT_TRUE(firstOldFrame.isValid());
	ASSERT_TRUE(capture(1));
	auto secondOldFrame = mManager->getFrame(mPortId, firstOldFrame.sequence());
	ASSERT_TRUE(secondOldFrame.isValid());

	mManager->close(mPort);
	mManager->acquire(mPortId);
	const auto beforeRelease = snapshot();
	EXPECT_EQ(beforeRelease.stops, 1);
	EXPECT_EQ(beforeRelease.closes, 0);
	EXPECT_EQ(beforeRelease.starts, 1);
	EXPECT_FALSE(mManager->getFrame(mPortId).isValid());

	firstOldFrame.release();
	EXPECT_EQ(snapshot().starts, 1);

	secondOldFrame.release();
	const auto afterRelease = snapshot();
	ASSERT_EQ(afterRelease.starts, 2);
	EXPECT_EQ(afterRelease.closes, 1);
	EXPECT_TRUE(afterRelease.returnedSlots.isEmpty());

	ASSERT_TRUE(capture(0));
	auto newFrame = mManager->getFrame(mPortId);
	ASSERT_TRUE(newFrame.isValid());
	newFrame.release();
	EXPECT_EQ(snapshot().returnedSlots, QVector<uint32_t> {0});
}

// Cancel the pending restart before releasing the last frame; capture must stay stopped.
TEST_F(CameraManagerTest, StopCancelsDeferredRestart)
{
	ASSERT_TRUE(capture(0));
	auto oldFrame = mManager->getFrame(mPortId);
	ASSERT_TRUE(oldFrame.isValid());

	mManager->close(mPort);
	mManager->acquire(mPortId);
	ASSERT_EQ(snapshot().starts, 1);
	mManager->release(mPortId);
	ASSERT_EQ(snapshot().closes, 0);

	oldFrame.release();
	const auto state = snapshot();
	EXPECT_EQ(state.starts, 1);
	EXPECT_EQ(state.closes, 1);
	EXPECT_TRUE(state.returnedSlots.isEmpty());
}

} // namespace
