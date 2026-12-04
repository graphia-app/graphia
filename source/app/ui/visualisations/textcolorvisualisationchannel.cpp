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

#include "textcolorvisualisationchannel.h"

#include <QObject>

using namespace Qt::Literals::StringLiterals;

void TextColorVisualisationChannel::apply(double value, ElementVisual& elementVisual) const
{
    elementVisual._textColor = ElementVisual::colorFrom(_colorGradient.get(value));
}

void TextColorVisualisationChannel::apply(const QString& value, ElementVisual& elementVisual) const
{
    if(value.isEmpty())
        return;

    elementVisual._textColor = ElementVisual::colorFrom(_colorPalette.get(value, indexOf(value)));
}

QString TextColorVisualisationChannelFactory::description(ElementType elementType, ValueType valueType) const
{
    switch(valueType)
    {
    case ValueType::Int:
    case ValueType::Float:
        return textForElementType(elementType,
            QObject::tr("The attribute will be visualised by continuously varying the colour of the "
                "node text using a gradient."),
            QObject::tr("The attribute will be visualised by continuously varying the colour of the "
                "edge text using a gradient."),
            QObject::tr("The attribute will be visualised by continuously varying the colour of the "
                "component text using a gradient."));

    case ValueType::String:
        return textForElementType(elementType,
            QObject::tr("This visualisation will be applied by assigning a colour to the node text "
                "which represents unique values of the attribute."),
            QObject::tr("This visualisation will be applied by assigning a colour to the edge text "
                "which represents unique values of the attribute."),
            QObject::tr("This visualisation will be applied by assigning a colour to the component "
                "text which represents unique values of the attribute."));

    default:
        break;
    }

    return {};
}

std::unique_ptr<VisualisationChannel> TextColorVisualisationChannelFactory::create(
    const VisualisationConfig& visualisationConfig) const
{
    return std::make_unique<TextColorVisualisationChannel>(visualisationConfig);
}
