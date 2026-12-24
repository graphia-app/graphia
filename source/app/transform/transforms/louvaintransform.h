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

#ifndef LOUVAINTRANSFORM_H
#define LOUVAINTRANSFORM_H

#include "app/attributes/attribute.h"
#include "app/transform/graphtransform.h"

#include "shared/utils/namedbool.h"
#include "shared/utils/redirects.h"

#include <QObject>
#include <QString>

#include <memory>

using namespace Qt::Literals::StringLiterals;

class LouvainTransform : public GraphTransform
{
public:
    explicit LouvainTransform(GraphModel* graphModel, NamedBool<"weighted"> weighted) :
        _graphModel(graphModel), _weighted(weighted) {}
    void apply(TransformedGraph& target) override;

private:
    GraphModel* _graphModel = nullptr;
    NamedBool<"weighted"> _weighted;
};

class LouvainTransformFactory : public GraphTransformFactory
{
public:
    QString name() const override { return u"LouvainCluster"_s; }
    QString displayName() const override { return QObject::tr("Louvain Cluster"); }

    static AttributeDeclaration clusterAttribute(NamedBool<"weighted"> weighted)
    {
        return
        {
            ._name = weighted ? u"WeightedLouvainCluster"_s : u"LouvainCluster"_s,
            ._displayName = weighted ? QObject::tr("Weighted Louvain Cluster") : QObject::tr("Louvain Cluster"),
            ._displayValueFns = Attribute::numberedDisplayValueFns(u"Cluster "_s, QObject::tr("Cluster %1"))
        };
    }

    static AttributeDeclaration clusterSizeAttribute(NamedBool<"weighted"> weighted)
    {
        return weighted ?
            AttributeDeclaration{._name = u"WeightedLouvainClusterSize"_s,  ._displayName = QObject::tr("Weighted Louvain Cluster Size")} :
            AttributeDeclaration{._name = u"LouvainClusterSize"_s,          ._displayName = QObject::tr("Louvain Cluster Size")};
    }

    AttributeDeclarations attributeDeclarations() const override { return {clusterAttribute("weighted"_no), clusterSizeAttribute("weighted"_no)}; }

    QString description() const override
    {
        return QObject::tr("%1 is a method for finding clusters by measuring edge "
            "density from within communities to neighbouring communities.")
            .arg(u::redirectLink("louvain", QObject::tr("Louvain Modularity")));
    }

    Category category() const override { return Category::Clustering; }

    GraphTransformParameters parameters() const override
    {
        return
        {
            GraphTransformParameter::create("Granularity")
                .setDisplayName(QObject::tr("Granularity"))
                .setType(ValueType::Float)
                .setDescription(QObject::tr("The size of the resultant clusters. "
                    "A larger granularity value results in smaller clusters."))
                .setInitialValue(0.5)
                .setRange(0.0, 1.0)
        };
    }

    DefaultVisualisations defaultVisualisations() const override
    {
        return
        {
            {
                ._attributeName = clusterAttribute("weighted"_no)._name, ._elementType = ElementType::Node,
                ._attributeValueType = ValueType::String, ._attributeFlags = {},
                ._channel = "Colour"
            }
        };
    }

    std::unique_ptr<GraphTransform> create(GraphModel& graphModel, const GraphTransformConfig&) const override
    {
        return std::make_unique<LouvainTransform>(&graphModel, "weighted"_no);
    }
};

class WeightedLouvainTransformFactory : public LouvainTransformFactory
{
public:
    QString name() const override { return u"WeightedLouvainCluster"_s; }
    QString displayName() const override { return QObject::tr("Weighted Louvain Cluster"); }

    AttributeDeclarations attributeDeclarations() const override { return {clusterAttribute("weighted"_yes), clusterSizeAttribute("weighted"_yes)}; }

    GraphTransformAttributeParameters attributeParameters() const override
    {
        return
        {
            {
                QObject::tr("Weighting Attribute"),
                ElementType::Edge, ValueType::Numerical,
                QObject::tr("The attribute whose value is used to weight edges.")
            }
        };
    }

    DefaultVisualisations defaultVisualisations() const override
    {
        return
        {
            {
                ._attributeName = clusterAttribute("weighted"_yes)._name, ._elementType = ElementType::Node,
                ._attributeValueType = ValueType::String, ._attributeFlags = {},
                ._channel = "Colour"
            }
        };
    }

    std::unique_ptr<GraphTransform> create(GraphModel& graphModel, const GraphTransformConfig&) const override
    {
        return std::make_unique<LouvainTransform>(&graphModel, "weighted"_yes);
    }
};

#endif // LOUVAINTRANSFORM_H
