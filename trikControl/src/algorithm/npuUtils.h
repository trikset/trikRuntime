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

#include <QtCore/QString>
#include <QtCore/QStringList>

namespace trikControl::npu {

/// Resolves @p path for a model or labels file.
///
/// Returns the absolute path when @p path exists as given or is absolute;
/// otherwise tries the media directory, logging a warning with both tried
/// locations when it is missing everywhere, and falls back to the absolute form
/// of @p path so the caller reports a useful "not found" path.
QString resolveMediaPath(const QString &path);

/// Loads non-empty class names from @p labelsPath, or from labels.txt next to
/// @p modelPath when @p labelsPath is empty.
///
/// Paths are resolved with resolveMediaPath(). Logs a warning and returns an
/// empty list when the file is missing, unreadable or has no non-empty lines.
QStringList loadLabels(const QString &modelPath, const QString &labelsPath, const char *owner);

/// Returns labels[index] when in range, otherwise the decimal index.
QString labelFor(const QStringList &labels, int index);

/// Clamps @p probability to [0, 1] and rounds it to a percentage (0..100).
int confidencePercent(float probability);

} // namespace trikControl::npu
