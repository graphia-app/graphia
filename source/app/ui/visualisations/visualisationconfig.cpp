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

#include "visualisationconfig.h"
#include "visualisationchannel.h"

#include "app/configgrammar.h"
#include "app/attributes/attribute.h"

#include "shared/utils/container.h"

#include <QLocale>
#include <QObject>
#include <QVariantList>

#include <algorithm>
#include <map>

using namespace Qt::Literals::StringLiterals;

bool VisualisationConfig::Parameter::operator==(const VisualisationConfig::Parameter& other) const
{
    return _name == other._name &&
            _value == other._value;
}

QString VisualisationConfig::Parameter::valueAsString(NamedBool<"forExpression"> forExpression) const
{
    struct Visitor
    {
        NamedBool<"forExpression"> _forExpression;

        explicit Visitor(NamedBool<"forExpression"> forExpression_) : _forExpression(forExpression_) {}

        QString operator()(double d) const { return QString::number(d, 'g', QLocale::FloatingPointShortest); }
        QString operator()(const QString& s) const
        {
            if(_forExpression)
                return LexyConfigGrammar::stringForExpression(s);

            return s;
        }
    };

    return std::visit(Visitor(forExpression), _value);
}

QVariantMap VisualisationConfig::asVariantMap() const
{
    QVariantMap map;

    QVariantList flags;
    flags.reserve(static_cast<int>(_flags.size()));
    for(const auto& flag : _flags)
        flags.append(flag);
    map.insert(u"flags"_s, flags);

    map.insert(u"attribute"_s, _attributeName);
    map.insert(u"channel"_s, _channelName);

    QVariantMap parameters;
    for(const auto& parameter : _parameters)
        parameters.insert(parameter._name, parameter.valueAsString("forExpression"_yes));
    map.insert(u"parameters"_s, parameters);

    return map;
}

QString VisualisationConfig::asString(NamedBool<"forDisplay"> forDisplay, const VisualisationChannelFactory* factory,
    const AttributeDisplayNameFn& attributeDisplayName) const
{
    QString s;

    if(!forDisplay && !_flags.empty())
    {
        s += u"["_s;
        for(const auto& flag : _flags)
        {
            if(s[s.length() - 1] != '[')
                s += u", "_s;

            s += flag;
        }
        s += u"] "_s;
    }

    if(forDisplay)
    {
        s += QObject::tr("%1 using %2").arg(attributeDisplayName ? attributeDisplayName(_attributeName) : _attributeName,
            factory != nullptr ? factory->displayName() : _channelName);
    }
    else
        s += u"%1 %2"_s.arg(Attribute::attributeNameForExpression(_attributeName),
            LexyConfigGrammar::stringForExpression(_channelName));

    if(!forDisplay && !_parameters.empty())
    {
        s += u" with "_s;

        for(const auto& parameter : _parameters)
            s += u" %1 = %2"_s.arg(parameter._name, parameter.valueAsString("forExpression"_yes));
    }

    if(forDisplay && !_flags.empty())
    {
        QString flagsString;

        for(const auto& flag : _flags)
        {
            if(!flagsString.isEmpty())
                flagsString += QObject::tr(", ");

            std::map<QString, QString> replacements =
            {
                {"assignByQuantity",    QObject::tr("Assigned By Quantity")},
                {"component",           QObject::tr("Applied Per Component")},
                {"invert",              QObject::tr("Inverted")}
            };

            if(replacements.contains(flag))
                flagsString += replacements.at(flag);
        }

        s = QObject::tr("%1 (%2)", "a visualisation and its options").arg(s, flagsString);
    }

    return s;
}

QString VisualisationConfig::parameterValue(const QString& name) const
{
    const auto parameter = std::ranges::find(_parameters, name, &Parameter::_name);
    if(parameter != _parameters.end())
        return parameter->valueAsString();

    return {};
}

bool VisualisationConfig::equals(const VisualisationConfig& other) const
{
    return _attributeName == other._attributeName &&
           _channelName == other._channelName &&
           !u::setsDiffer(_parameters, other._parameters) &&
           !u::setsDiffer(_flags, other._flags);
}

bool VisualisationConfig::isFlagSet(const QString& flag) const
{
    return std::ranges::contains(_flags, flag);
}
