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

#include "colorpalette.h"

#include "shared/utils/color.h"
#include "shared/utils/json.h"

#include <QRegularExpression>
#include <QDebug>

#include <cstddef>
#include <numeric>
#include <string>

using namespace Qt::Literals::StringLiterals;

ColorPalette::ColorPalette(const QString& descriptor)
{
    auto jsonDocument = parseJsonFrom(descriptor.toUtf8());

    if(jsonDocument.is_null())
    {
        qDebug() << "ColorPalette failed to parse" << descriptor;
        return;
    }

    if(!jsonDocument.is_object())
    {
        qDebug() << "ColorPalette is not an object" << descriptor;
        return;
    }

    const bool hasAutoColors = jsonDocument.contains("autoColors");
    const bool hasFixedColors = jsonDocument.contains("fixedColors");

    if(!hasAutoColors && !hasFixedColors)
    {
        qDebug() << "ColorPalette does not contain autoColors or fixedColors";
        return;
    }

    const auto autoColorsValue = jsonDocument["autoColors"];
    auto fixedColorsValue = jsonDocument["fixedColors"];

    if(!autoColorsValue.is_array() && !fixedColorsValue.is_object())
    {
        qDebug() << "ColorPalette does not have autoColors array or fixedColors object";
        return;
    }

    if(hasAutoColors && autoColorsValue.is_array())
    {
        for(const auto& color : autoColorsValue)
        {
            if(!color.is_string())
            {
                qDebug() << "ColorPalette.autoColors contains a non-string";
                continue;
            }

            const auto colorString = QString::fromStdString(color.get<std::string>());
            _colors.emplace_back(colorString);
        }
    }

    if(hasFixedColors && fixedColorsValue.is_object())
    {
        for(const auto& i : fixedColorsValue.items())
        {
            if(!i.value().is_string())
            {
                qDebug() << "ColorPalette.fixedColors contains a non-string";
                continue;
            }

            const auto value = QString::fromStdString(i.key());
            const auto colorString = QString::fromStdString(i.value().get<std::string>());

            _fixedColors[value] = colorString;
        }
    }

    if(jsonDocument.contains("defaultColor"))
    {
        const auto defaultColorValue = jsonDocument["defaultColor"];

        if(!defaultColorValue.is_string())
        {
            qDebug() << "ColorPalette.defaultColor is not a string";
            return;
        }

        const auto defaultColorString = QString::fromStdString(defaultColorValue);
        _defaultColor = QColor(defaultColorString);
    }
}

QColor ColorPalette::get(const QString& value, int index) const
{
    if(_fixedColors.contains(value))
    {
        // Fixed colors always take precedence
        auto fixedColor = _fixedColors.at(value);
        return fixedColor;
    }

    if(index < 0)
    {
        // No index available, so derive one from the value itself

        QString nonDigitValue;
        index = 0;

        // Sum up all the sections of digits in the value
        static const QRegularExpression re(uR"(([^\d]*)(\d*)([^\d]*))"_s);
        auto i = re.globalMatch(value);
        while(i.hasNext())
        {
            const auto m = i.next();
            if(m.hasMatch())
            {
                const auto prefix = m.captured(1);
                const auto digits = m.captured(2);
                const auto postfix = m.captured(3);

                nonDigitValue += prefix + postfix;

                if(!digits.isEmpty())
                {
                    bool success = false;
                    const auto n = digits.toInt(&success);

                    if(success)
                        index += n;
                }
            }
        }

        // Add the unicode values of each non-digit character to the total
        index = std::accumulate(nonDigitValue.cbegin(), nonDigitValue.cend(), index,
            [](int sum, QChar c) { return sum + c.unicode(); });
    }

    if(!_colors.empty())
    {
        const auto colorIndex = static_cast<size_t>(index) % _colors.size();
        const auto color = _colors.at(colorIndex);
        auto h = color.hue();
        auto s = color.saturation();
        auto v = color.value();

        auto hueIndex = index / static_cast<int>(_colors.size());
        if(hueIndex > 0)
        {
            if(_defaultColor.isValid())
                return _defaultColor;

            // If the base color has low saturation or
            // low value, adjust these before touching the hue
            if(s < 128 && (hueIndex > 1 || v >= 128))
            {
                hueIndex--;
                s += 128;
            }

            if(v < 128)
            {
                hueIndex--;
                v += 128;
            }

            // Rotate the hue around the base hue
            const int hRange = 90;
            int hValue = (hueIndex * 31) % hRange;
            if(hValue > (hRange / 2))
                hValue -= hRange;
            hValue += 360;

            h = (h + hValue) % 360;
        }

        return QColor::fromHsv(h, s, v);
    }

    if(_defaultColor.isValid())
        return _defaultColor;

    return u::colorForString(value);
}
