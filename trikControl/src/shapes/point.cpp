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

#include "point.h"

using namespace trikControl;

Point::Point(int x, int y, const QColor &color, int penWidth)
	: Shape(color, penWidth)
	, mCoord(QPoint(x, y))
{
}

void Point::draw(QPainter *painter) const
{
	painter->setPen(QPen(mColor, mPenWidth, Qt::SolidLine, Qt::SquareCap, Qt::BevelJoin));
	painter->drawPoint(mCoord);
}

bool Point::equals(const Shape *other) const
{
	const auto *point = dynamic_cast<const Point *>(other);
	return point && mCoord == point->mCoord;
}
