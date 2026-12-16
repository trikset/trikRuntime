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

// clazy:excludeall=returning-void-expression
// clazy:excludeall=ctor-missing-parent-argument
// clazy:excludeall=missing-qobject-macro

#include <cmath>
#include <random>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <Eigen/Core>

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEventLoop>
#include <QtCore/QVector>

#include <trikHal/iioFileInterface.h>
#include <trikKernel/configurer.h>
#include <trikKernel/timeVal.h>

#include "ellipsoidFit.h"
#include "magnetometerSensor.h"
#include "stubHardwareAbstraction.h"

namespace {

constexpr int kSampleCount = 500;
constexpr double kFieldStrength = 400.0;
constexpr double kGoldenAngleFactor = 3.0 - 2.2360679774997896964;

/// Builds a deterministic cloud of raw magnetometer readings for all sensor
/// orientations: raw = softIron * (field * unitDirection) + bias.
std::vector<Eigen::Vector3d> syntheticCloud(const Eigen::Vector3d &bias, const Eigen::Matrix3d &softIron,
	int count = kSampleCount, double noise = 0.0)
{
	std::vector<Eigen::Vector3d> points;
	points.reserve(static_cast<std::size_t>(count));

	// NOLINTNEXTLINE(cert-msc51-cpp)
	std::mt19937 rng(12345);
	std::normal_distribution<double> normal(0.0, 1.0);
	const double pi = std::acos(-1.0);

	for (int i = 0; i < count; ++i) {
		const double z = 1.0 - 2.0 * (static_cast<double>(i) + 0.5) / static_cast<double>(count);
		const double r = std::sqrt(std::max(0.0, 1.0 - z * z));
		const double phi = pi * kGoldenAngleFactor * static_cast<double>(i);
		const Eigen::Vector3d direction(r * std::cos(phi), r * std::sin(phi), z);

		Eigen::Vector3d point = softIron * (kFieldStrength * direction) + bias;
		if (noise > 0.0) {
			point += noise * Eigen::Vector3d(normal(rng), normal(rng), normal(rng));
		}
		points.push_back(point);
	}

	return points;
}

struct CorrectedCloudStats {
	double meanRadius = 0.0;
	double relativeStdDev = 0.0;
};

CorrectedCloudStats correctedCloudStats(const trikControl::EllipsoidFit &fit,
	const std::vector<Eigen::Vector3d> &points)
{
	double sum = 0.0;
	double sumSquares = 0.0;
	for (const auto &point : points) {
		const double radius = (fit.transform * (point - fit.center)).norm();
		sum += radius;
		sumSquares += radius * radius;
	}

	const auto count = static_cast<double>(points.size());
	const double mean = sum / count;
	const double variance = std::max(0.0, sumSquares / count - mean * mean);
	return CorrectedCloudStats {mean, std::sqrt(variance) / mean};
}

/// Minimal IIO character device that exposes a 3-axis magnetometer and lets
/// the test emit synthetic samples.
class FakeMagnetometerIio : public trikHal::IIOFileInterface
{
public:
	explicit FakeMagnetometerIio(QString fileName)
		: mFileName(std::move(fileName))
	{
	}

	bool open() override
	{
		mOpened = true;
		return true;
	}

	bool close() override
	{
		mOpened = false;
		return true;
	}

	[[nodiscard]] QString fileName() const override
	{
		return mFileName;
	}

	[[nodiscard]] bool isOpened() const override
	{
		return mOpened;
	}

	[[nodiscard]] QVector<trikHal::IIOChannelInfo> channels() const override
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

	[[nodiscard]] int channelValueIndex(trikHal::IIOChanType type, trikHal::IIOAxis axis) const override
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

	[[nodiscard]] int recordBytes() const override
	{
		return 6;
	}

	[[nodiscard]] bool hasTimestamp() const override
	{
		return false;
	}

	void emitSample(int x, int y, int z)
	{
		trikHal::IIOSample sample;
		sample.values = QVector<int> {x, y, z};
		sample.time = trikKernel::TimeVal {0, 0};
		Q_EMIT newData(sample);
	}

private:
	QString mFileName;
	bool mOpened = false;
};

class FakeHardwareAbstraction : public trikHal::stub::StubHardwareAbstraction
{
public:
	trikHal::IIOFileInterface *createIIOFile(const QString &fileName) const override
	{
		auto *file = new FakeMagnetometerIio(fileName);
		mIio = file;
		return file;
	}

	[[nodiscard]] FakeMagnetometerIio *iio() const
	{
		return mIio;
	}

private:
	mutable FakeMagnetometerIio *mIio = nullptr;
};

}

TEST(MagnetometerCalibration, SphereWithHardIronIsRecovered)
{
	const Eigen::Vector3d bias(120.0, -80.0, 200.0);
	const auto points = syntheticCloud(bias, Eigen::Matrix3d::Identity());
	const auto fit = trikControl::fitEllipsoid(points);

	ASSERT_TRUE(fit.valid);
	EXPECT_LT((fit.center - bias).norm(), 1.0e-6);
	EXPECT_LT(correctedCloudStats(fit, points).relativeStdDev, 1.0e-5);
}

TEST(MagnetometerCalibration, SoftIronAndHardIronAreRecoveredWhenOriginIsOutsideEllipsoid)
{
	Eigen::Matrix3d softIron;
	softIron << 1.2, 0.08, 0.02, 0.08, 0.75, -0.04, 0.02, -0.04, 0.5;

	const Eigen::Vector3d bias(120.0, -80.0, 200.0);
	const auto points = syntheticCloud(bias, softIron);
	const auto fit = trikControl::fitEllipsoid(points);

	ASSERT_TRUE(fit.valid);
	EXPECT_LT((fit.center - bias).norm(), 1.0e-6);
	const auto stats = correctedCloudStats(fit, points);
	EXPECT_GT(stats.meanRadius, 0.0);
	EXPECT_LT(stats.relativeStdDev, 1.0e-5);

	const auto inverseSoftIron = softIron.inverse();
	for (const auto &point : points) {
		const auto corrected = (fit.transform * (point - fit.center)).normalized();
		const auto expected = (inverseSoftIron * (point - bias)).normalized();
		EXPECT_GT(corrected.dot(expected), 1.0 - 1.0e-6);
	}
}

TEST(MagnetometerCalibration, RotatedSoftIronIsRecovered)
{
	Eigen::Matrix3d softIron;
	softIron << 1.2, 0.08, 0.02, 0.08, 0.75, -0.04, 0.02, -0.04, 0.5;
	const Eigen::Matrix3d rotation =
		Eigen::AngleAxisd(0.7, Eigen::Vector3d(0.3, 0.7, 0.2).normalized()).toRotationMatrix();
	const Eigen::Vector3d bias(120.0, -80.0, 200.0);
	const auto points = syntheticCloud(bias, rotation * softIron);
	const auto fit = trikControl::fitEllipsoid(points);

	ASSERT_TRUE(fit.valid);
	EXPECT_LT((fit.center - bias).norm(), 1.0e-6);
	EXPECT_LT(correctedCloudStats(fit, points).relativeStdDev, 1.0e-5);
}

TEST(MagnetometerCalibration, NoisyCloudStillCalibrates)
{
	Eigen::Matrix3d softIron;
	softIron << 1.2, 0.08, 0.02, 0.08, 0.75, -0.04, 0.02, -0.04, 0.5;
	const Eigen::Vector3d bias(120.0, -80.0, 200.0);
	const auto points = syntheticCloud(bias, softIron, kSampleCount, 1.0);
	const auto fit = trikControl::fitEllipsoid(points);

	ASSERT_TRUE(fit.valid);
	EXPECT_LT((fit.center - bias).norm(), 1.0);
	EXPECT_LT(correctedCloudStats(fit, points).relativeStdDev, 0.01);
}

TEST(MagnetometerCalibration, NoisyQuantizedCloudWithUnevenCoverageCalibrates)
{
	Eigen::Matrix3d softIron;
	softIron << 1.2, 0.08, 0.02, 0.08, 0.75, -0.04, 0.02, -0.04, 0.5;
	const Eigen::Vector3d bias(120.0, -80.0, 200.0);
	constexpr double kNoiseSigma = 2.0;
	constexpr double kMaxCenterError = 2.5;
	constexpr double kMaxRadiusSpread = 0.02;
	constexpr double kMaxMeanAngularErrorDeg = 1.0;

	// NOLINTNEXTLINE(cert-msc51-cpp)
	std::mt19937 rng(67890);
	std::normal_distribution<double> normal(0.0, 1.0);
	std::vector<Eigen::Vector3d> points;
	std::vector<Eigen::Vector3d> directions;
	points.reserve(kSampleCount);
	directions.reserve(kSampleCount);

	for (int i = 0; i < kSampleCount; ++i) {
		Eigen::Vector3d direction(normal(rng), normal(rng), normal(rng));
		direction.normalize();

		Eigen::Vector3d raw = softIron * (kFieldStrength * direction) + bias;
		raw += kNoiseSigma * Eigen::Vector3d(normal(rng), normal(rng), normal(rng));

		// Real IIO samples are rounded to integer 16-bit channel values.
		const auto quantize = [](double value) { return static_cast<double>(std::lround(value)); };
		raw = Eigen::Vector3d(quantize(raw.x()), quantize(raw.y()), quantize(raw.z()));
		points.push_back(raw);
		directions.push_back(direction);
	}

	const auto fit = trikControl::fitEllipsoid(points);
	ASSERT_TRUE(fit.valid);
	EXPECT_LT((fit.center - bias).norm(), kMaxCenterError);
	EXPECT_LT(correctedCloudStats(fit, points).relativeStdDev, kMaxRadiusSpread);

	const double pi = std::acos(-1.0);
	double angleSum = 0.0;
	for (std::size_t i = 0; i < points.size(); ++i) {
		const auto corrected = (fit.transform * (points.at(i) - fit.center)).normalized();
		const double dot = std::max(-1.0, std::min(1.0, corrected.dot(directions.at(i))));
		angleSum += std::acos(dot);
	}

	const double meanAngularErrorDeg = angleSum / static_cast<double>(points.size()) * 180.0 / pi;
	EXPECT_LT(meanAngularErrorDeg, kMaxMeanAngularErrorDeg);
}

TEST(MagnetometerCalibration, RejectsTooFewPoints)
{
	const auto points = syntheticCloud(Eigen::Vector3d::Zero(), Eigen::Matrix3d::Identity(), 11);
	EXPECT_FALSE(trikControl::fitEllipsoid(points).valid);
}

TEST(MagnetometerCalibration, RejectsCoplanarPoints)
{
	std::vector<Eigen::Vector3d> points;
	for (int i = 0; i < 64; ++i) {
		const double angle = 2.0 * std::acos(-1.0) * static_cast<double>(i) / 64.0;
		points.emplace_back(400.0 * std::cos(angle), 400.0 * std::sin(angle), 0.0);
	}

	EXPECT_FALSE(trikControl::fitEllipsoid(points).valid);
}

TEST(MagnetometerCalibration, RejectsExtremelyElongatedCloud)
{
	Eigen::Matrix3d softIron = Eigen::Matrix3d::Identity();
	softIron(2, 2) = 0.001;
	const auto points = syntheticCloud(Eigen::Vector3d::Zero(), softIron);
	EXPECT_FALSE(trikControl::fitEllipsoid(points).valid);
}

TEST(MagnetometerCalibration, SensorCalibratesSyntheticCloud)
{
	const trikKernel::Configurer configurer(QStringLiteral("./test-system-config.xml"),
		QStringLiteral("./test-model-config.xml"));
	FakeHardwareAbstraction hardware;
	trikControl::MagnetometerSensor sensor(QStringLiteral("boardImuPort"), configurer, hardware);

	ASSERT_EQ(sensor.status(), trikControl::DeviceInterface::Status::ready);
	auto *iio = hardware.iio();
	ASSERT_NE(iio, nullptr);

	Eigen::Matrix3d softIron;
	softIron << 1.2, 0.08, 0.02, 0.08, 0.75, -0.04, 0.02, -0.04, 0.5;
	const Eigen::Vector3d bias(120.0, -80.0, 200.0);
	const auto points = syntheticCloud(bias, softIron);

	sensor.calibrate(50);
	for (const auto &point : points) {
		iio->emitSample(static_cast<int>(std::lround(point.x())), static_cast<int>(std::lround(point.y())),
			static_cast<int>(std::lround(point.z())));
	}

	QElapsedTimer wait;
	wait.start();
	while (!sensor.isCalibrated() && wait.elapsed() < 1000) {
		QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
	}

	ASSERT_TRUE(sensor.isCalibrated());
	const auto values = sensor.getCalibrationValues();
	ASSERT_EQ(values.size(), 12);
	EXPECT_LT((Eigen::Vector3d(values.at(0), values.at(1), values.at(2)) - bias).norm(), 1.0);

	double sum = 0.0;
	double sumSquares = 0.0;
	const int calibratedCount = 120;
	for (int i = 0; i < calibratedCount; ++i) {
		const auto &point = points.at(static_cast<std::size_t>(i));
		const int rawX = static_cast<int>(std::lround(point.x()));
		const int rawY = static_cast<int>(std::lround(point.y()));
		const int rawZ = static_cast<int>(std::lround(point.z()));
		iio->emitSample(rawX, rawY, rawZ);

		const auto corrected = sensor.read();
		ASSERT_EQ(corrected.size(), 3);
		const double radius = std::sqrt(
			static_cast<double>(corrected.at(0) * corrected.at(0) + corrected.at(1) * corrected.at(1)
					    + corrected.at(2) * corrected.at(2)));
		sum += radius;
		sumSquares += radius * radius;

		const auto raw = sensor.readRawData();
		ASSERT_EQ(raw.size(), 3);
		EXPECT_EQ(raw.at(0), rawX);
		EXPECT_EQ(raw.at(1), rawY);
		EXPECT_EQ(raw.at(2), rawZ);
	}

	const double mean = sum / calibratedCount;
	const double variance = std::max(0.0, sumSquares / calibratedCount - mean * mean);
	EXPECT_GT(mean, 0.0);
	EXPECT_LT(std::sqrt(variance) / mean, 0.01);
}
