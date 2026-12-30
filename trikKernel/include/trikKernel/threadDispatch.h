// Copyright 2026 CyberTech Labs Ltd.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#pragma once

#include <QtCore/QMetaObject>
#include <QtCore/QPointer>
#include <QtCore/QThread>
#include <type_traits>

namespace trikKernel {

template<Qt::ConnectionType Connection = Qt::AutoConnection, typename Func>
auto ensureOnThread(QObject *obj, Func &&func) -> decltype(auto)
{
	using ResultType = decltype(func());

	if (QThread::currentThread() == obj->thread()) {
		return func();
	}

	if constexpr (std::is_void_v<ResultType>) {
		if constexpr (Connection == Qt::BlockingQueuedConnection) {
			QMetaObject::invokeMethod(obj, std::forward<Func>(func)
				, Qt::BlockingQueuedConnection);
		} else {
			QPointer<QObject> guard(obj);
			QMetaObject::invokeMethod(obj, [
				guard
				, func = std::forward<Func>(func)
			]() {
				if (!guard.isNull()) {
					func();
				}
			}, Qt::QueuedConnection);
		}
		return;
	} else {
		ResultType result {};
		QMetaObject::invokeMethod(obj, [
			&result
			, func = std::forward<Func>(func)
		]() mutable {
			result = func();
		}, Qt::BlockingQueuedConnection);
		return result;
	}
}

template<Qt::ConnectionType Connection = Qt::AutoConnection, typename Func>
auto ensureOnThread(const QObject *obj, Func &&func) -> decltype(auto)
{
	return ensureOnThread<Connection>(
		const_cast<QObject *>(obj)
		, std::forward<Func>(func));
}

} // namespace trikKernel