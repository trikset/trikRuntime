/* Copyright 2015 CyberTech Labs ltd.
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

#include "shape.h"

namespace trikControl {

/// Presents a line to draw on display.
class Line : public Shape
{
public:
	/// Line defined by its end points (x1,y1) and (x2, y2).
	Line(int x1, int y1, int x2, int y2, const QColor &color, int penWidth);

	void draw(QPainter *painter) const override;

	bool equals(const Shape *other) const override;

private:
	QPoint mCoord1;
	QPoint mCoord2;
};

}
