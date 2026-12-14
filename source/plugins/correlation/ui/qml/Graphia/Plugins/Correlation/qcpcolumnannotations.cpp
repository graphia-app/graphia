/* Copyright © 2013-2025 Tim Angus
 * Copyright © 2013-2025 Tom Freeman
 *
 * This file is part of Graphia.
 *
 * Graphia is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Graphia is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Graphia.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "qcpcolumnannotations.h"

#include "shared/utils/color.h"

#include "shared/ui/visualisations/defaultgradients.h"
#include "shared/ui/visualisations/defaultpalettes.h"

#include <algorithm>
#include <utility>

QCPColumnAnnotations::QCPColumnAnnotations(QCPAxis* keyAxis, QCPAxis* valueAxis) :
    QCPAbstractPlottable(keyAxis, valueAxis),
    _colorGradient(Defaults::GRADIENT),
    _colorPalette(Defaults::PALETTE)
{}

double QCPColumnAnnotations::selectTest(const QPointF&, bool, QVariant*) const
{
    // We don't care about selection
    return -1.0;
}

QCPRange QCPColumnAnnotations::getKeyRange(bool& foundRange, QCP::SignDomain) const
{
    foundRange = true;
    return mKeyAxis->range();
}

QCPRange QCPColumnAnnotations::getValueRange(bool& foundRange, QCP::SignDomain, const QCPRange&) const
{
    foundRange = true;
    return mValueAxis->range();
}

void QCPColumnAnnotations::setData(size_t y, std::vector<size_t> indices,
    bool selected, size_t offset, const ColumnAnnotation* columnAnnotation)
{
    _rows.emplace(y, Row{._indices = std::move(indices), ._selected = selected,
        ._offset = offset, ._columnAnnotation = columnAnnotation});
}

void QCPColumnAnnotations::resolveRects()
{
    const auto colorFor = [this](const Row& row, size_t index) -> QColor
    {
        const auto* annotation = row._columnAnnotation;
        const auto& value = annotation->valueAt(index);

        if(value.isEmpty())
            return Qt::transparent;

        if(!annotation->isNumeric())
        {
            const auto offsetByPrime = row._offset * 13;
            const auto colorIndex = annotation->uniqueIndexOf(value) + offsetByPrime;
            return _colorPalette.get(value, static_cast<int>(colorIndex));
        }

        return _colorGradient.get(annotation->normalisedNumericValueAt(index));
    };

    for(const auto& [y, row] : _rows)
    {
        if(row._indices.empty())
            continue;

        size_t left = 0;
        size_t right = 0;
        size_t width = 0;

        auto currentValue = row._columnAnnotation->valueAt(row._indices.at(0));
        auto currentColor = colorFor(row, row._indices.front());

        for(const auto index : row._indices)
        {
            const auto& value = row._columnAnnotation->valueAt(index);

            if(value != currentValue)
            {
                _rects[row._columnAnnotation->name()].emplace_back(Rect
                {
                    ._x = left, ._y = y, ._width = width,
                    ._value = currentValue, ._color = currentColor,
                    ._selected = row._selected
                });

                left = right;
                currentValue = value;
                currentColor = colorFor(row, index);
            }

            right++;
            width = right - left;
        }

        _rects[row._columnAnnotation->name()].emplace_back(Rect
        {
            ._x = left, ._y = y, ._width = width,
            ._value = currentValue, ._color = currentColor,
            ._selected = row._selected
        });
    }
}

const QCPColumnAnnotations::Rect* QCPColumnAnnotations::rectAt(size_t x, const ColumnAnnotation& annotation) const
{
    const auto& name = annotation.name();

    if(!_rects.contains(name))
        return nullptr;

    const auto& rects = _rects.at(name);

    const auto rect = std::ranges::find_if(rects, [x](const auto& candidate)
        { return x >= candidate._x && x < (candidate._x + candidate._width); });

    return rect != rects.end() ? &*rect : nullptr;
}

int QCPColumnAnnotations::widthForValue(const QCPPainter* painter, const QString& value)
{
    if(!_valueWidths.contains(value))
    {
        const auto& fontMetrics = painter->fontMetrics();
        _valueWidths.emplace(value, fontMetrics.boundingRect(value).width());
    }

    return _valueWidths.at(value);
}

void QCPColumnAnnotations::renderRect(QCPPainter* painter, const Rect& r)
{
    const auto xPixel = mKeyAxis->coordToPixel(static_cast<double>(r._x));
    const auto yPixel = mValueAxis->coordToPixel(static_cast<double>(r._y));

    QRectF rect(xPixel - _halfCellWidth, yPixel - _cellHeight,
        (static_cast<double>(r._width) * _cellWidth), _cellHeight);

    // Don't continue if the rectangle is outside the clipping bounds
    if(!rect.intersects(painter->clipBoundingRect()))
        return;

    QColor color;

    if(!r._value.isEmpty() && !r._selected)
        color = QColor::fromHsl(r._color.hue(), 20, std::max(r._color.lightness(), 150));
    else
        color = r._color;

    painter->setPen(color);
    painter->setBrush(color);
    painter->drawRect(rect);

    if(r._selected)
    {
        // Always keep the text onscreen if possible
        rect = rect.intersected(painter->clipBoundingRect());

        const auto textMargin = 1.0;
        rect.setLeft(rect.left() + textMargin);
        rect.setRight(rect.right() - textMargin);

        if(static_cast<qreal>(widthForValue(painter, r._value)) <= rect.width())
        {
            const auto textColor = u::contrastingColor(color);
            painter->setPen(textColor);

            painter->drawText(rect, Qt::AlignLeft | Qt::AlignVCenter, r._value, &rect);
        }
    }
}

void QCPColumnAnnotations::draw(QCPPainter* painter)
{
    _cellWidth = mKeyAxis->coordToPixel(1.0) -  mKeyAxis->coordToPixel(0.0);
    _cellHeight = mValueAxis->coordToPixel(0.0) - mValueAxis->coordToPixel(1.0);
    _halfCellWidth = _cellWidth * 0.5;

    auto font = painter->font();
    font.setPixelSize(static_cast<int>(_cellHeight * 0.7));
    painter->setFont(font);

    for(const auto& [y, rects] : _rects)
    {
        for(const auto& rect : rects)
            renderRect(painter, rect);
    }
}

void QCPColumnAnnotations::drawLegendIcon(QCPPainter*, const QRectF&) const
{
    // Don't need a legend
}
