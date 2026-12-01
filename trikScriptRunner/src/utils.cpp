/* Copyright 2014 - 2015 Dmitry Mordvinov, CyberTech Labs Ltd.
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

#include "utils.h"

#include <QtCore/QDateTime>
#ifndef TRIK_NOQSCRIPT
#include <QtScript/QScriptValueIterator>
#else
#include <QtQml/QJSValueIterator>
#endif

using namespace trikScriptRunner;

ScriptValue Utils::clone(const ScriptValue &prototype, ScriptEngine * const engine)
{
	ScriptValue copy;
#ifndef TRIK_NOQSCRIPT
	if (prototype.isFunction()) {
		// Functions can not be copied across script engines, so they actually will not be copied.
		return prototype;
	} else if (prototype.isArray()) {
		copy = engine->newArray();
		copy.setData(prototype.data());
	} else if (prototype.isBool()) {
		copy = ScriptValue(engine, prototype.toBool());
	} else if (prototype.isNumber()) {
		copy = ScriptValue(engine, prototype.toNumber());
	} else if (prototype.isString()) {
		copy = ScriptValue(engine, prototype.toString());
	} else if (prototype.isRegExp()) {
		copy = engine->newRegExp(prototype.toRegExp());
	} else if (prototype.isDate()) {
		copy = engine->newDate(prototype.toDateTime());
	} else if (prototype.isQObject()) {
		copy = engine->newQObject(prototype.toQObject());
	} else if (prototype.isQMetaObject()) {
		copy = engine->newQMetaObject(prototype.toQMetaObject());
	} else if (prototype.isNull()) {
		copy = ScriptValue();
	} else if (prototype.isObject()) {
		if (prototype.toString() == "[object Math]"
				|| prototype.toString() == "[object Object]"
				|| prototype.toString() == "[object JSON]"
				)
		{
			// Do not copy intrinsic objects, we will not be able to copy their functions properly anyway.
			return prototype;
		}

		copy = engine->newObject();
		copy.setData(prototype.data());
	} else {
		copy = prototype;
	}
#else
	// QJSEngine path: QJSValue has no [[Data]] internal property, no Function/QMetaObject/Date/RegExp constructors.
	if (prototype.isCallable() || prototype.toString().startsWith("[object ")) {
		return prototype;
	} else if (prototype.isArray()) {
		copy = engine->newArray();
	} else if (prototype.isBool() || prototype.isNumber() || prototype.isString()) {
		return prototype;
	} else if (prototype.isQObject()) {
		return prototype;
	} else if (prototype.isNull() || prototype.isUndefined()) {
		return ScriptValue();
	} else if (prototype.isObject()) {
		copy = engine->newObject();
	} else {
		return prototype;
	}
#endif

	copyRecursivelyTo(prototype, copy, engine);
	return copy;
}

bool Utils::hasProperty(const ScriptValue &object, const QString &property)
{
#ifndef TRIK_NOQSCRIPT
	QScriptValueIterator iterator(object);
#else
	QJSValueIterator iterator(object);
#endif
	while (iterator.hasNext()) {
		iterator.next();
		if (iterator.name() == property) {
			return true;
		}
	}

	return false;
}

void Utils::copyRecursivelyTo(const ScriptValue &prototype, ScriptValue &target, ScriptEngine *engine)
{
#ifndef TRIK_NOQSCRIPT
	QScriptValueIterator iterator(prototype);
	while (iterator.hasNext()) {
		iterator.next();
		ScriptValue const value = clone(iterator.value(), engine);
		if (value.engine() == engine) {
			target.setProperty(iterator.name(), value);
		}
	}
#else
	QJSValueIterator iterator(prototype);
	while (iterator.hasNext()) {
		iterator.next();
		target.setProperty(iterator.name(), clone(iterator.value(), engine));
	}
#endif
}