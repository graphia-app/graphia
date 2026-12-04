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

#include "colorvisualisationchannel.h"
#include "visualisationconfig.h"

#include "app/preferences.h"

#include <QObject>

using namespace Qt::Literals::StringLiterals;

ColorVisualisationChannel::ColorVisualisationChannel(const VisualisationConfig& visualisationConfig)
{
    for(const auto& parameter : visualisationConfig._parameters)
    {
        if(parameter._name == u"gradient"_s)
            _colorGradient = ColorGradient(parameter.valueAsString());
        else if(parameter._name == u"palette"_s)
            _colorPalette = ColorPalette(parameter.valueAsString());
    }
}

void ColorVisualisationChannel::apply(double value, ElementVisual& elementVisual) const
{
    elementVisual._outerColor = ElementVisual::colorFrom(_colorGradient.get(value));
}

void ColorVisualisationChannel::apply(const QString& value, ElementVisual& elementVisual) const
{
    if(value.isEmpty())
        return;

    elementVisual._outerColor = ElementVisual::colorFrom(_colorPalette.get(value, indexOf(value)));
}

QString ColorVisualisationChannelFactory::description(ElementType elementType, ValueType valueType) const
{
    switch(valueType)
    {
    case ValueType::Int:
    case ValueType::Float:
        return textForElementType(elementType,
            QObject::tr("The attribute will be visualised by continuously varying the colour of the "
                "node using a gradient."),
            QObject::tr("The attribute will be visualised by continuously varying the colour of the "
                "edge using a gradient."),
            QObject::tr("The attribute will be visualised by continuously varying the colour of the "
                "component using a gradient."));

    case ValueType::String:
        return textForElementType(elementType,
            QObject::tr("This visualisation will be applied by assigning a colour to the node which "
                "represents unique values of the attribute."),
            QObject::tr("This visualisation will be applied by assigning a colour to the edge which "
                "represents unique values of the attribute."),
            QObject::tr("This visualisation will be applied by assigning a colour to the component "
                "which represents unique values of the attribute."));

    default:
        break;
    }

    return {};
}

QVariantMap ColorVisualisationChannelFactory::defaultParameters(ValueType valueType) const
{
    QVariantMap parameters;

    switch(valueType)
    {
    case ValueType::Int:
    case ValueType::Float:
        parameters.insert(u"gradient"_s,
            u::pref(u"visuals/defaultGradient"_s).toString());
        break;

    case ValueType::String:
        parameters.insert(u"palette"_s,
            u::pref(u"visuals/defaultPalette"_s).toString());
        break;

    default:
        break;
    }

    return parameters;
}

std::unique_ptr<VisualisationChannel> ColorVisualisationChannelFactory::create(
    const VisualisationConfig& visualisationConfig) const
{
    return std::make_unique<ColorVisualisationChannel>(visualisationConfig);
}
