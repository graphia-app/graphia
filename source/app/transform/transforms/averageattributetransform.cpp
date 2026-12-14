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

#include "averageattributetransform.h"

#include "app/transform/transformedgraph.h"

#include "app/graph/graphmodel.h"

#include <QtGlobal>

#include <type_traits>
#include <cstddef>
#include <map>

static Alert averageAttributeTransformConfigIsValid(const GraphModel& graphModel,
    const GraphTransformConfig& config)
{
    const auto& attributeNames = config.attributeNames();
    if(attributeNames.size() != 2)
        return {AlertType::Error, QObject::tr("Invalid parameters")};

    const auto firstAttribute = graphModel.attributeExists(attributeNames.at(0)) ?
        graphModel.attributeValueByName(attributeNames.at(0)) : Attribute{};
    const auto secondAttribute = graphModel.attributeExists(attributeNames.at(1)) ?
        graphModel.attributeValueByName(attributeNames.at(1)) : Attribute{};

    if(firstAttribute.elementType() != secondAttribute.elementType())
    {
        return {AlertType::Error,
            QObject::tr("Attributes must both be node or edge attributes, not a mixture")};
    }

    return {AlertType::None, {}};
}

QString AverageAttributeTransform::meanAttributeName(const QString& sourceAttributeName,
    const QString& sharedValuesAttributeName)
{
    const auto compact = [](const QString& attributeName)
    {
        auto name = Attribute::prettify(attributeName);
        name.removeIf([](QChar c) { return c.isSpace() || c == u'›'; });
        return name;
    };

    return u"Mean%1Of%2"_s.arg(compact(sourceAttributeName), compact(sharedValuesAttributeName));
}

void AverageAttributeTransform::apply(TransformedGraph& target)
{
    setPhase(QObject::tr("Averaging Attribute"));

    const auto alert = averageAttributeTransformConfigIsValid(*_graphModel, config());
    if(alert._type != AlertType::None)
    {
        addAlert(alert);
        return;
    }

    const auto sharedValuesAttributeName = config().attributeNames().at(0);
    const auto sourceAttributeName = config().attributeNames().at(1);

    auto sharedValuesAttribute = _graphModel->attributeValueByName(sharedValuesAttributeName);
    auto sourceAttribute = _graphModel->attributeValueByName(sourceAttributeName);

    const auto sourceAttributeDisplayName = _graphModel->attributeDisplayName(sourceAttributeName);
    const auto sharedValuesAttributeDisplayName = _graphModel->attributeDisplayName(sharedValuesAttributeName);

    auto& meanAttribute = _graphModel->createAttribute(meanAttributeName(sourceAttributeName, sharedValuesAttributeName))
        .setDisplayName(QObject::tr("Mean %1 of %2")
        .arg(sourceAttributeDisplayName, sharedValuesAttributeDisplayName))
        .setDescription(QObject::tr("The mean of %1 for each value of %2.")
        .arg(sourceAttributeDisplayName, sharedValuesAttributeDisplayName))
        .setFlag(AttributeFlag::AutoRange);

    const auto setAverageFunction = [&](const auto& elementIds)
    {
        using E = std::remove_reference_t<decltype(elementIds)>::value_type;

        struct SharedValue
        {
            size_t _count = 0;
            double _total = 0.0;

            double mean() const { return _total / static_cast<double>(_count); }
        };

        std::map<QString, SharedValue> values;
        ElementIdArray<E, const SharedValue*> elementValues(target);

        for(const auto elementId : elementIds)
        {
            const auto value = sharedValuesAttribute.stringValueOf(elementId);

            if(!value.isEmpty())
            {
                auto* v = &values[value];
                v->_count++;
                v->_total += sourceAttribute.numericValueOf(elementId);
                elementValues[elementId] = v;
            }
        }

        ElementIdArray<E, double> averages(target);
        ElementIdArray<E, bool> missing(target, false);
        bool anyMissing = false;

        for(const auto elementId : elementIds)
        {
            // Elements with no shared value have no mean
            if(elementValues[elementId] == nullptr)
            {
                missing.set(elementId, true);
                anyMissing = true;
                continue;
            }

            averages[elementId] = elementValues[elementId]->mean();
        }

        meanAttribute.setFloatValueFn([averages](E elementId)
        {
            return averages[elementId];
        });

        if(anyMissing)
        {
            meanAttribute.setValueMissingFn([missing](E elementId)
            {
                return missing.get(elementId);
            });
        }
    };

    switch(sourceAttribute.elementType())
    {
    case ElementType::Node: setAverageFunction(target.nodeIds()); break;
    case ElementType::Edge: setAverageFunction(target.edgeIds()); break;
    default: qFatal("Unhandled ElementType"); break;
    }
}

bool AverageAttributeTransformFactory::configIsValid(const GraphModel& graphModel, const GraphTransformConfig& graphTransformConfig) const
{
    return averageAttributeTransformConfigIsValid(graphModel, graphTransformConfig)._type == AlertType::None;
}

std::unique_ptr<GraphTransform> AverageAttributeTransformFactory::create(
    GraphModel& graphModel, const GraphTransformConfig&) const
{
    return std::make_unique<AverageAttributeTransform>(graphModel);
}
