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

#ifndef ELEMENTVISUAL_H
#define ELEMENTVISUAL_H

#include "shared/ui/visualisations/ielementvisual.h"

#include <QColor>
#include <QString>

#include <array>
#include <cstdint>

struct ElementVisual : IElementVisual
{
    using Color = std::array<uint8_t, 4>;

    static Color colorFrom(const QColor& color)
    {
        if(!color.isValid())
            return {};

        return {static_cast<uint8_t>(color.red()), static_cast<uint8_t>(color.green()),
            static_cast<uint8_t>(color.blue()), static_cast<uint8_t>(color.alpha())};
    }

    static bool isSet(const Color& color) { return color != Color{}; }

    float _size = -1.0f;
    Color _outerColor = {};
    Color _innerColor = {};
    float _textSize = -1.0f;
    Color _textColor = {};
    Flags<VisualFlags> _state = VisualFlags::None;
    QString _text;

    float size() const override { return _size; }
    QColor outerColor() const override { return qColorFrom(_outerColor); }
    QColor innerColor() const override { return qColorFrom(_innerColor); }
    QString text() const override { return _text; }
    float textSize() const override { return _textSize; }
    QColor textColor() const override { return qColorFrom(_textColor); }
    Flags<VisualFlags> state() const override { return _state; }

private:
    static QColor qColorFrom(const Color& color)
    {
        if(!isSet(color))
            return {};

        return {color.at(0), color.at(1), color.at(2), color.at(3)};
    }
};

#endif // ELEMENTVISUAL_H
