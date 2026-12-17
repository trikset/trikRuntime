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

#include <cmath>
#include <random>
#include <vector>

#include <gtest/gtest.h>

#include <Eigen/Core>

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEventLoop>
#include <QtCore/qmath.h>

#include <trikKernel/configurer.h>

#include "ellipsoidFit.h"
#include "magnetometerSensor.h"
#include "stubs/fakeHardwareAbstraction.h"
#include "stubs/fakeIio.h"

using tests::FakeHardwareAbstraction;

namespace {

constexpr int kSampleCount = 500;
constexpr double kFieldStrength = 400.0;
constexpr double kGoldenAngleFactor = 3.0 - 2.2360679774997896964;

/// Returns the hard-iron offset used by the synthetic sensor model.
Eigen::Vector3d hardIronOffset()
{
	return {120.0, -80.0, 200.0};
}

/// Returns the anisotropic soft-iron distortion used by the synthetic sensor model.
Eigen::Matrix3d softIronDistortion()
{
	Eigen::Matrix3d softIron;
	softIron << 1.2, 0.08, 0.02, 0.08, 0.75, -0.04, 0.02, -0.04, 0.5;
	return softIron;
}

/// Maps a unit field direction to a raw magnetometer reading.
Eigen::Vector3d rawSample(const Eigen::Vector3d &direction, const Eigen::Matrix3d &softIron,
	const Eigen::Vector3d &bias)
{
	return softIron * (kFieldStrength * direction) + bias;
}

/// Rounds a raw reading to integer IIO LSB.
int quantizeToLsb(double value)
{
	return static_cast<int>(std::lround(value));
}

/// Builds a deterministic Fibonacci-sphere cloud of raw magnetometer readings.
std::vector<Eigen::Vector3d> syntheticCloud(const Eigen::Vector3d &bias, const Eigen::Matrix3d &softIron,
	int count = kSampleCount)
{
	std::vector<Eigen::Vector3d> points;
	points.reserve(static_cast<std::size_t>(count));

	for (int i = 0; i < count; ++i) {
		const double z = 1.0 - 2.0 * (static_cast<double>(i) + 0.5) / static_cast<double>(count);
		const double r = std::sqrt(std::max(0.0, 1.0 - z * z));
		const double phi = M_PI * kGoldenAngleFactor * static_cast<double>(i);
		const Eigen::Vector3d direction(r * std::cos(phi), r * std::sin(phi), z);

		points.emplace_back(rawSample(direction, softIron, bias));
	}

	return points;
}

/// Mean radius and relative spread of corrected cloud samples.
struct CloudStats {
	double meanRadius = 0.0;
	double relativeStdDev = 0.0;
};

/// Computes radial statistics of @param points relative to the origin.
CloudStats radiusStats(const std::vector<Eigen::Vector3d> &points)
{
	double sum = 0.0;
	double sumSquares = 0.0;
	for (const auto &point : points) {
		const double radius = point.norm();
		sum += radius;
		sumSquares += radius * radius;
	}

	const auto count = static_cast<double>(points.size());
	const double mean = sum / count;
	const double variance = std::max(0.0, sumSquares / count - mean * mean);
	return CloudStats {mean, std::sqrt(variance) / mean};
}

/// Applies @param fit to @param points and returns their radial statistics.
CloudStats correctedCloudStats(const trikControl::EllipsoidFit &fit, const std::vector<Eigen::Vector3d> &points)
{
	std::vector<Eigen::Vector3d> corrected;
	corrected.reserve(points.size());
	for (const auto &point : points) {
		corrected.emplace_back(fit.transform * (point - fit.center));
	}

	return radiusStats(corrected);
}

}

TEST(MagnetometerCalibration, SphereWithHardIronIsRecovered)
{
	const auto bias = hardIronOffset();
	const auto points = syntheticCloud(bias, Eigen::Matrix3d::Identity());
	const auto fit = trikControl::fitEllipsoid(points);

	ASSERT_TRUE(fit.valid);
	EXPECT_LT((fit.center - bias).norm(), 1.0e-6);
	EXPECT_LT(correctedCloudStats(fit, points).relativeStdDev, 1.0e-5);
}

TEST(MagnetometerCalibration, SoftIronAndHardIronAreRecoveredWhenOriginIsOutsideEllipsoid)
{
	const auto softIron = softIronDistortion();
	const auto bias = hardIronOffset();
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
	const Eigen::Matrix3d rotation =
		Eigen::AngleAxisd(0.7, Eigen::Vector3d(0.3, 0.7, 0.2).normalized()).toRotationMatrix();
	const auto bias = hardIronOffset();
	const auto points = syntheticCloud(bias, rotation * softIronDistortion());
	const auto fit = trikControl::fitEllipsoid(points);

	ASSERT_TRUE(fit.valid);
	EXPECT_LT((fit.center - bias).norm(), 1.0e-6);
	EXPECT_LT(correctedCloudStats(fit, points).relativeStdDev, 1.0e-5);
}

TEST(MagnetometerCalibration, NoisyQuantizedCloudWithUnevenCoverageCalibrates)
{
	const auto softIron = softIronDistortion();
	const auto bias = hardIronOffset();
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

		Eigen::Vector3d raw = rawSample(direction, softIron, bias);
		raw += kNoiseSigma * Eigen::Vector3d(normal(rng), normal(rng), normal(rng));

		// Real IIO samples are rounded to integer 16-bit channel values.
		raw = Eigen::Vector3d(static_cast<double>(quantizeToLsb(raw.x())),
			static_cast<double>(quantizeToLsb(raw.y())), static_cast<double>(quantizeToLsb(raw.z())));
		points.push_back(raw);
		directions.push_back(direction);
	}

	const auto fit = trikControl::fitEllipsoid(points);
	ASSERT_TRUE(fit.valid);
	EXPECT_LT((fit.center - bias).norm(), kMaxCenterError);
	EXPECT_LT(correctedCloudStats(fit, points).relativeStdDev, kMaxRadiusSpread);

	double angleSum = 0.0;
	for (std::size_t i = 0; i < points.size(); ++i) {
		const auto corrected = (fit.transform * (points.at(i) - fit.center)).normalized();
		const double dot = std::max(-1.0, std::min(1.0, corrected.dot(directions.at(i))));
		angleSum += std::acos(dot);
	}

	const double meanAngularErrorDeg = qRadiansToDegrees(angleSum / static_cast<double>(points.size()));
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
		const double angle = 2.0 * M_PI * static_cast<double>(i) / 64.0;
		points.emplace_back(kFieldStrength * std::cos(angle), kFieldStrength * std::sin(angle), 0.0);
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
	// Reuse an existing configured port; FakeHardwareAbstraction supplies the magnetometer IIO device.
	trikControl::MagnetometerSensor sensor(QStringLiteral("boardImuPort"), configurer, hardware);

	ASSERT_EQ(sensor.status(), trikControl::DeviceInterface::Status::ready);
	auto *iio = hardware.iio();
	ASSERT_NE(iio, nullptr);

	const auto softIron = softIronDistortion();
	const auto bias = hardIronOffset();
	const auto points = syntheticCloud(bias, softIron);

	sensor.calibrate(50);
	for (const auto &point : points) {
		iio->emitSample(quantizeToLsb(point.x()), quantizeToLsb(point.y()), quantizeToLsb(point.z()));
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

	std::vector<Eigen::Vector3d> correctedPoints;
	const int calibratedCount = 120;
	correctedPoints.reserve(calibratedCount);
	for (int i = 0; i < calibratedCount; ++i) {
		const auto &point = points.at(static_cast<std::size_t>(i));
		const int rawX = quantizeToLsb(point.x());
		const int rawY = quantizeToLsb(point.y());
		const int rawZ = quantizeToLsb(point.z());
		iio->emitSample(rawX, rawY, rawZ);

		const auto corrected = sensor.read();
		ASSERT_EQ(corrected.size(), 3);
		correctedPoints.emplace_back(corrected.at(0), corrected.at(1), corrected.at(2));

		const auto raw = sensor.readRawData();
		ASSERT_EQ(raw.size(), 3);
		EXPECT_EQ(raw.at(0), rawX);
		EXPECT_EQ(raw.at(1), rawY);
		EXPECT_EQ(raw.at(2), rawZ);
	}

	const auto stats = radiusStats(correctedPoints);
	EXPECT_GT(stats.meanRadius, 0.0);
	EXPECT_LT(stats.relativeStdDev, 0.01);
}
