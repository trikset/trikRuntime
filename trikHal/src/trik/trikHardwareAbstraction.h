/* Copyright 2015 Yurii Litvinov and CyberTech Labs Ltd.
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

#include "hardwareAbstractionInterface.h"

#include <memory>

#include <QtCore/QScopedPointer>

namespace trikHal {

class FramePoolAllocator;

namespace trik {

/// Hardware abstraction layer for a real robot.
class TrikHardwareAbstraction : public HardwareAbstractionInterface
{
public:
	TrikHardwareAbstraction();
	~TrikHardwareAbstraction() override;

	PeripheryI2cInterface &peripheryI2c() override;
	PeripheryI2cInterface *createPeripheryI2c() override;
	PeripheryI2cInterface *createCommonI2c(uint8_t regSize) override;
	UsbDeviceInterface *createUsbDevice() override;
	SystemConsoleInterface &systemConsole() override;

	[[nodiscard]] EventFileInterface *createEventFile(const QString &fileName) const override;
	[[nodiscard]] FifoInterface *createFifo(const QString &fileName) const override;
	[[nodiscard]] IIOFileInterface *createIIOFile(const QString &fileName) const override;
	[[nodiscard]] InputDeviceFileInterface *createInputDeviceFile(const QString &fileName) const override;
	[[nodiscard]] OutputDeviceFileInterface *createOutputDeviceFile(const QString &fileName) const override;
	[[nodiscard]] VideoDeviceFileInterface *createVideoDeviceFile( // NOLINT(google-default-arguments)
		const QString &devicePath, uint32_t width, uint32_t height, uint32_t fourcc,
		bool isWebcam = false) const override;
	[[nodiscard]] FbOutputInterface *createFbOutput() const override;
	[[nodiscard]] RgaInterface *createRga() const override;
	[[nodiscard]] DmaHeapInterface *createDmaHeap() const override;
	[[nodiscard]] RknnSessionInterface *createRknnSession() const override;
	FrameBufferPtr acquireFrameBuffer(const FrameFormat &format, int count) override;

private:
	/// I2C bus communicator.
	QScopedPointer<PeripheryI2cInterface> mI2c;

	/// System console abstraction.
	QScopedPointer<SystemConsoleInterface> mSystemConsole;

	/// Hidden source of reusable output buffers.
	std::shared_ptr<FramePoolAllocator> mFramePoolAllocator;
};

}
}
