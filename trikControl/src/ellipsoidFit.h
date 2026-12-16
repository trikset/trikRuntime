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

#include <cmath>
#include <cstddef>
#include <vector>

#include <Eigen/Core>
#include <Eigen/Eigenvalues>
#include <Eigen/QR>

namespace trikControl {

/// Result of a hard/soft-iron ellipsoid fit.
///
/// The measured magnetometer cloud (over all orientations, without dynamic
/// disturbances) is an ellipsoid. The fit returns its centre (hard iron) and a
/// linear map that turns the ellipsoid into a sphere of roughly constant radius
/// (soft iron). For a raw sample p the calibrated value is
///
///   transform * (p - center),
///
/// whose norm is approximately the same for every orientation.
struct EllipsoidFit {
	Eigen::Vector3d center = Eigen::Vector3d::Zero();
	Eigen::Matrix3d transform = Eigen::Matrix3d::Identity();

	/// RMS algebraic residual of the normalized linear fit. A small value means
	/// the samples are well described by a general ellipsoid.
	double rmsResidual = 0.0;

	/// Ratio of the longest to the shortest semi-axis of the fitted ellipsoid.
	/// Values close to 1 describe a nearly spherical cloud, large values indicate
	/// a strongly distorted (or degenerate) fit.
	double axisRatio = 0.0;

	/// Number of finite samples actually used by the fit.
	std::size_t usedPoints = 0;

	bool valid = false;
};

namespace ellipsoidFitDetail {

constexpr int kCoefficients = 9;
constexpr std::size_t kMinPoints = 12;

/// Reject fits whose longest semi-axis exceeds the shortest one by this factor,
/// and fits whose normalized algebraic residual is above this level.
constexpr double kMaxAxisRatio = 100.0;
constexpr double kMaxResidual = 0.25;

/// Maximum allowed ratio between the largest and the smallest diagonal element
/// of the QR factor R. Guards against almost dependent columns, i.e. a cloud
/// that does not span enough independent directions (near-coplanar data).
constexpr double kMaxCondition = 1.0e6;

/// Column layout of the design matrix for
///   a x^2 + b y^2 + c z^2 + 2h xy + 2g xz + 2f yz + p x + q y + r z = 1.
enum Column { XX = 0, YY = 1, ZZ = 2, XY = 3, XZ = 4, YZ = 5, X = 6, Y = 7, Z = 8 };

inline void fillRow(Eigen::Matrix<double, Eigen::Dynamic, kCoefficients> &design, int row, const Eigen::Vector3d &u)
{
	design(row, XX) = u.x() * u.x();
	design(row, YY) = u.y() * u.y();
	design(row, ZZ) = u.z() * u.z();
	design(row, XY) = 2.0 * u.x() * u.y();
	design(row, XZ) = 2.0 * u.x() * u.z();
	design(row, YZ) = 2.0 * u.y() * u.z();
	design(row, X) = u.x();
	design(row, Y) = u.y();
	design(row, Z) = u.z();
}

/// Checks the conditioning of a completed QR factorization by comparing the
/// largest and the smallest diagonal element of R.
template<typename QrType>
inline bool hasAcceptableConditioning(const QrType &qr)
{
	const Eigen::MatrixXd r = qr.matrixR().topLeftCorner(kCoefficients, kCoefficients);
	const auto diagonal = r.diagonal().cwiseAbs();
	const double maxDiagonal = diagonal.maxCoeff();
	const double minDiagonal = diagonal.minCoeff();

	return maxDiagonal > 0.0 && minDiagonal > maxDiagonal / kMaxCondition;
}

} // namespace ellipsoidFitDetail

/// Fits a general ellipsoid to at least 12 finite samples with a linear
/// least-squares fit of
///
///   a x^2 + b y^2 + c z^2 + 2h xy + 2g xz + 2f yz + p x + q y + r z = 1,
///
/// then completes the square to find the centre and a scaled matrix square root
/// of the quadratic form. Returns an invalid result if the samples are too few,
/// (near-)coplanar, badly distributed, or do not form a reasonable ellipsoid.
inline EllipsoidFit fitEllipsoid(const std::vector<Eigen::Vector3d> &points)
{
	using namespace ellipsoidFitDetail;

	EllipsoidFit result;

	// Step 1: keep only finite samples and estimate their mean radius. It is
	// used purely as a numerical scale; dividing by it leaves the geometry
	// unchanged but keeps the least-squares system well conditioned.
	std::vector<Eigen::Vector3d> finite;
	finite.reserve(points.size());
	double radiusSum = 0.0;
	for (const auto &point : points) {
		if (!point.allFinite()) {
			continue;
		}

		finite.push_back(point);
		radiusSum += point.norm();
	}

	const auto sampleCount = static_cast<int>(finite.size());
	if (finite.size() < kMinPoints) {
		return result;
	}

	const auto scale = radiusSum / static_cast<double>(sampleCount);
	if (!(scale > 0.0) || !std::isfinite(scale)) {
		return result;
	}

	// Step 2: build the least-squares system design * c = 1. Each row holds the
	// nine monomials of one normalized sample; c is the unknown ellipsoid.
	Eigen::Matrix<double, Eigen::Dynamic, kCoefficients> design(sampleCount, kCoefficients);
	for (auto i = 0; i < sampleCount; ++i) {
		fillRow(design, i, finite[static_cast<std::size_t>(i)] / scale);
	}
	const Eigen::VectorXd rhs = Eigen::VectorXd::Ones(sampleCount);

	// Step 3: solve with a column-pivoted QR. Pivoting makes the factorization
	// rank-revealing and stable; reject clouds without nine independent
	// directions or with an almost singular design matrix.
	Eigen::ColPivHouseholderQR<Eigen::Matrix<double, Eigen::Dynamic, kCoefficients>> qr(design);
	if (qr.rank() < kCoefficients || !hasAcceptableConditioning(qr)) {
		return result;
	}

	const Eigen::VectorXd solution = qr.solve(rhs);
	if (!solution.allFinite()) {
		return result;
	}

	// Step 4: require the samples to be well described by a single ellipsoid.
	const double residual = (design * solution - rhs).norm() / std::sqrt(static_cast<double>(sampleCount));
	if (!std::isfinite(residual) || residual >= kMaxResidual) {
		return result;
	}

	// Step 5: split the solution into the symmetric quadratic form M and the
	// linear part n, giving the surface x^T M x + n^T x = 1.
	Eigen::Matrix3d quadratic;
	quadratic << solution(XX), solution(XY), solution(XZ), solution(XY), solution(YY), solution(YZ), solution(XZ),
		solution(YZ), solution(ZZ);
	Eigen::Vector3d linear = solution.segment<3>(X);

	// Step 6: diagonalize M = V diag(eigenvalues) V^T. The eigenvalues are
	// proportional to the inverse squared semi-axes (semi-axis = 1/sqrt(lambda)).
	Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> solver(quadratic);
	if (solver.info() != Eigen::Success) {
		return result;
	}

	Eigen::Vector3d eigenvalues = solver.eigenvalues();
	// The equation is homogeneous up to the right-hand side. When the origin
	// lies outside the ellipsoid, the solution to "= 1" is the negated form
	// of the surface, so M is negative definite; flip the whole equation to
	// get the positive-definite quadratic form. Indefinite or singular M does
	// not describe an ellipsoid.
	double equationRhs = 1.0;
	if (eigenvalues.minCoeff() <= 0.0) {
		if (eigenvalues.maxCoeff() >= 0.0) {
			return result;
		}

		eigenvalues = -eigenvalues;
		quadratic = -quadratic;
		linear = -linear;
		equationRhs = -1.0;
	}

	// Step 7: reject degenerate shapes. Longest/shortest semi-axis is
	// sqrt(lambda_max / lambda_min).
	const double axisRatio = std::sqrt(eigenvalues.maxCoeff() / eigenvalues.minCoeff());
	if (!std::isfinite(axisRatio) || axisRatio > kMaxAxisRatio) {
		return result;
	}

	const Eigen::Matrix3d &eigenvectors = solver.eigenvectors();

	// Step 8: complete the square to find the centre b = -1/2 M^-1 n.
	const Eigen::Matrix3d quadraticInverse =
		eigenvectors * eigenvalues.cwiseInverse().asDiagonal() * eigenvectors.transpose();
	const Eigen::Vector3d centerNormalized = -0.5 * (quadraticInverse * linear);

	// After the shift the surface is (x - b)^T M (x - b) = radiusSquared.
	const double radiusSquared = equationRhs + centerNormalized.dot(quadratic * centerNormalized);
	if (!(radiusSquared > 0.0) || !std::isfinite(radiusSquared)) {
		return result;
	}

	// Step 9: build sqrt(M) in the eigenbasis and the soft-iron map
	// A = (T / k) sqrt(M), which turns the ellipsoid into a sphere of radius T.
	const Eigen::Matrix3d root = eigenvectors * eigenvalues.cwiseSqrt().asDiagonal() * eigenvectors.transpose();
	const Eigen::Vector3d center = centerNormalized * scale;

	// Step 10: choose T as the mean raw radius so the corrected values stay in
	// the raw-LSB scale. The filter only uses the direction, but a sensible
	// magnitude keeps the integer rounding harmless.
	double target = 0.0;
	for (const auto &point : finite) {
		target += (point - center).norm();
	}

	target /= static_cast<double>(sampleCount);
	if (!(target > 0.0) || !std::isfinite(target)) {
		return result;
	}

	const double factor = target / (std::sqrt(radiusSquared) * scale);

	result.center = center;
	result.transform = factor * root;
	result.rmsResidual = residual;
	result.axisRatio = axisRatio;
	result.usedPoints = finite.size();
	result.valid = result.center.allFinite() && result.transform.allFinite();
	return result;
}

} // namespace trikControl
