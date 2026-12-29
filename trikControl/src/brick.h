/* Copyright 2013 - 2016 Yurii Litvinov and CyberTech Labs Ltd.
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

#include <QtCore/QHash>
#include <QtCore/QMutex>
#include <QtCore/QProcess>
#include <QtCore/QScopedPointer>
#include <QtCore/QSharedPointer>

#include <trikKernel/configurer.h>
#include <trikKernel/differentOwnerPointer.h>
#include <trikKernel/asyncProcessPool.h>
#include <functional>
#include "internalBrickInterface.h"
#include "translation.h"

namespace trikHal {
class HardwareAbstractionInterface;
class MspI2cInterface;
}

namespace trikControl {

class AnalogSensor;
class Battery;
class ColorSensor;
class DigitalSensor;
class Display;
class Encoder;
class EventDevice;
class Fifo;
class Gamepad;
class GyroSensor;
class MspCommunicatorInterface;
class Keys;
class Led;
class LineSensor;
class ModuleLoader;
class ObjectSensor;
class SoundSensor;
class PowerMotor;
class PwmCapture;
class RangeSensor;
class ServoMotor;
class TonePlayer;
class VectorSensor;
class CameraDeviceInterface;
class I2cCommunicator;
class Lidar;
class IrCameraInterface;
class VideoSensorManager;
class CameraManager;

/// Class representing TRIK controller board and devices installed on it, also provides access
/// to peripherals like motors and sensors.
/// Is NOT thread-safe.
class /* TRIKCONTROL_EXPORT for ScriptRunner/PythonQt */ TRIKCONTROL_EXPORT Brick : public InternalBrickInterface
{
	Q_OBJECT

public:
	/// Constructor.
	/// @param systemConfig - file name (with path) of system config, absolute or relative to current directory.
	/// @param modelConfig - file name (with path) of model config, absolute or relative to current directory.
	/// @param mediaPath - path to the directory with media files (it is expected to be ending with "/").
	Brick(const QString &systemConfig, const QString &modelConfig, const QString &mediaPath);

	/// Secondary constructor, takes explicit hardware abstraction object.
	/// @param hardwareAbstraction - hardware abstraction layer implementation.
	/// @param systemConfig - file name (with path) of system config, absolute or relative to current directory.
	/// @param modelConfig - file name (with path) of model config, absolute or relative to current directory.
	/// @param mediaPath - path to the directory with media files (it is expected to be ending with "/").
	Brick(trikHal::HardwareAbstractionInterface &hardwareAbstraction, const QString &systemConfig,
		const QString &modelConfig, const QString &mediaPath);

	~Brick() override;

	void reset() override;

	trikControl::DisplayWidgetInterface *graphicsWidget() override;

	QString configVersion() const override;

public Q_SLOTS:
	void configure(const QString &portName, const QString &deviceName) override;

	void playSound(const QString &soundFileName) override;

	void playTone(int hzFreq, int msDuration) override;

	void say(const QString &text) override;

	void stop() override;

	// NOLINTNEXTLINE(google-default-arguments)
	void startVideoTranslation(const QString &port, const QVariant &params = QVariant()) override;

	void stopVideoTranslation(const QString &port) override;

	trikControl::MotorInterface *motor(const QString &port) override;

	trikControl::PwmCaptureInterface *pwmCapture(const QString &port) override;

	trikControl::SensorInterface *sensor(const QString &port) override;

	trikControl::LidarInterface *lidar() override;

	QStringList motorPorts(MotorInterface::Type type) const override;

	QStringList pwmCapturePorts() const override;

	QStringList sensorPorts(SensorInterface::Type type) const override;

	QStringList encoderPorts() const override;

	trikControl::VectorSensorInterface *accelerometer() override;

	trikControl::GyroSensorInterface *gyroscope() override;

	trikControl::LineSensorInterface *lineSensor(const QString &port) override;

	trikControl::ColorSensorInterface *colorSensor(const QString &port) override;

	trikControl::ObjectSensorInterface *objectSensor(const QString &port) override;

	trikControl::I2cDeviceInterface *i2c(int bus, int address, int regSize) override;

	trikControl::I2cDeviceInterface *smBusI2c(int bus, int address) override;

	QVector<uint8_t> getStillImage(const QString &port) override;

	trikControl::SoundSensorInterface *soundSensor(const QString &port) override;

	trikControl::EncoderInterface *encoder(const QString &port) override;

	trikControl::BatteryInterface *battery() override;

	trikControl::KeysInterface *keys() override;

	trikControl::DisplayInterface *display() override;

	trikControl::LedInterface *led() override;

	trikControl::GamepadInterface *gamepad() override;

	trikControl::FifoInterface *fifo(const QString &port) override;

	trikControl::MarkerInterface *marker() override;

	trikControl::IrCameraInterface *irCamera() override;

	trikControl::EventDeviceInterface *eventDevice(const QString &deviceFile) override;

	void stopEventDevice(const QString &deviceFile) override;

private:
	Brick(const trikKernel::DifferentOwnerPointer<trikHal::HardwareAbstractionInterface> &hardwareAbstraction,
		const QString &systemConfig, const QString &modelConfig, const QString &mediaPath);

	/// Stops the translation on @p port. If @p keepCamera is true the camera is
	/// only streamed off (kept acquired) so a subsequent sensor init can switch
	/// the DSP algorithm without a slow camera reopen; otherwise it is released.
	void stopVideoTranslationInternal(const QString &port, bool keepCamera);

	/// Stops any mjpg-streamer daemons left over from a previous (crashed) run,
	/// so a fresh Brick starts clean instead of leaving orphaned streamers.
	void stopOrphanedStreamers();

	/// Deinitializes and properly shuts down device on a given port.
	void shutdownDevice(const QString &port);

	/// Creates and configures a device on a given port.
	void createDevice(const QString &port);

	I2cDeviceInterface *createI2cDevice(int bus, int address,
		const std::function<trikHal::MspI2cInterface *(void)> &factory);

	/// Hardware absraction object that is used to provide communication with real robot hardware or to simulate it.
	/// Has or hasn't ownership depending on whether it was created by Brick itself or passed from outside.
	trikKernel::DifferentOwnerPointer<trikHal::HardwareAbstractionInterface> mHardwareAbstraction;

	QScopedPointer<MspCommunicatorInterface> mMspCommunicator;
	QScopedPointer<ModuleLoader> mModuleLoader;

	QScopedPointer<VectorSensor> mAccelerometer;
	QScopedPointer<GyroSensor> mGyroscope;
	QScopedPointer<Battery> mBattery;
	QScopedPointer<Keys> mKeys;
	QScopedPointer<Display> mDisplay;
	QScopedPointer<Led> mLed;
	QScopedPointer<Gamepad> mGamepad;
	QScopedPointer<TonePlayer> mTonePlayer;
	QHash<QString, CameraDeviceInterface *> mCameras; // Has ownership, keyed by port.
	QScopedPointer<IrCameraInterface> mIrCamera;
	QScopedPointer<VideoSensorManager> mVideoSensorManager;
	QSharedPointer<CameraManager> mCameraManager;
	QHash<QString, ServoMotor *> mServoMotors; // Has ownership.
	QHash<QString, PwmCapture *> mPwmCaptures; // Has ownership.
	QHash<QString, PowerMotor *> mPowerMotors; // Has ownership.
	QHash<QString, AnalogSensor *> mAnalogSensors; // Has ownership.
	QHash<QString, Encoder *> mEncoders; // Has ownership.
	QHash<QString, DigitalSensor *> mDigitalSensors; // Has ownership.
	QHash<QString, RangeSensor *> mRangeSensors; // Has ownership.
	QHash<QString, SoundSensor *> mSoundSensors; // Has ownership.
	QHash<QString, Lidar *> mLidars; // Has ownership.
	QHash<QString, Fifo *> mFifos; // Has ownership.
	QHash<QString, EventDeviceInterface *> mEventDevices; // Has ownership.
	QHash<uint16_t, I2cDeviceInterface *> mI2cDevices; // Has ownership.

	QString mPlayWavFileCommand;
	QString mPlayMp3FileCommand;
	QString mMediaPath;

	/// Async processes (audio playback, shell commands) that may need to be killed on abort.
	trikKernel::AsyncProcessPool mAsyncProcessPool {this};

	/// Active translations keyed by port.
	QHash<QString, Translation> mTranslations;

	trikKernel::Configurer mConfigurer;
};

} // namespace trikControl
