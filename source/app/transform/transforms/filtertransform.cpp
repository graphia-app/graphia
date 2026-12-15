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

#include "filtertransform.h"
#include "app/transform/transformedgraph.h"
#include "app/attributes/conditionfncreator.h"

#include "app/graph/graphmodel.h"
#include "app/graph/componentmanager.h"
#include "app/graph/graphcomponent.h"

#include "shared/utils/utils.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <vector>

void FilterTransform::apply(TransformedGraph& target)
{
    setPhase(QObject::tr("Filtering"));

    // The elements to be filtered are calculated first and then removed, because
    // removing elements during the filtering could affect the result of filter functions

    switch(_elementType)
    {
    case ElementType::Node:
    {
        const auto conditionFn = CreateConditionFnFor::node(*_graphModel, config()._condition);
        if(conditionFn == nullptr)
        {
            addAlert(AlertType::Error, QObject::tr("Invalid condition"));
            return;
        }

        std::vector<NodeId> removees;

        for(const auto nodeId : target.nodeIds())
        {
            if(target.typeOf(nodeId) == MultiElementType::Tail)
                continue;

            if(u::exclusiveOr(conditionFn(nodeId), _invert))
            {
                const auto mergedNodeIds = target.mergedNodeIdsForNodeId(nodeId);
                removees.insert(removees.end(), mergedNodeIds.begin(), mergedNodeIds.end());
            }
        }

        const auto numRemovees = static_cast<uint64_t>(removees.size());
        uint64_t progress = 0;
        for(const auto nodeId : removees)
        {
            target.mutableGraph().removeNode(nodeId);
            setProgress(static_cast<int>((progress++ * 100) / numRemovees));
        }
        break;
    }

    case ElementType::Edge:
    {
        const auto conditionFn = CreateConditionFnFor::edge(*_graphModel, config()._condition);
        if(conditionFn == nullptr)
        {
            addAlert(AlertType::Error, QObject::tr("Invalid condition"));
            return;
        }

        std::vector<EdgeId> removees;

        std::ranges::copy_if(target.edgeIds(), std::back_inserter(removees),
            [&](EdgeId edgeId) { return u::exclusiveOr(conditionFn(edgeId), _invert); });

        const auto numRemovees = static_cast<uint64_t>(removees.size());
        uint64_t progress = 0;
        for(const auto edgeId : removees)
        {
            target.mutableGraph().removeEdge(edgeId);
            setProgress(static_cast<int>((progress++ * 100) / numRemovees));
        }
        break;
    }

    case ElementType::Component:
    {
        const auto conditionFn = CreateConditionFnFor::component(*_graphModel, config()._condition);
        if(conditionFn == nullptr)
        {
            addAlert(AlertType::Error, QObject::tr("Invalid condition"));
            return;
        }

        const ComponentManager componentManager(target);
        std::vector<NodeId> removees;

        for(const auto componentId : componentManager.componentIds())
        {
            const auto* component = componentManager.componentById(componentId);
            if(u::exclusiveOr(conditionFn(*component), _invert))
            {
                const auto nodeIds = target.mutableGraph().mergedNodeIdsForNodeIds(component->nodeIds());
                removees.insert(removees.end(), nodeIds.begin(), nodeIds.end());
            }
        }

        const auto numRemovees = static_cast<uint64_t>(removees.size());
        uint64_t progress = 0;
        for(const auto nodeId : removees)
        {
            target.mutableGraph().removeNode(nodeId);
            setProgress(static_cast<int>((progress++ * 100) / numRemovees));
        }
        break;
    }

    default:
        break;
    }
}

std::unique_ptr<GraphTransform> FilterTransformFactory::create(GraphModel& graphModel, const GraphTransformConfig&) const
{
    return std::make_unique<FilterTransform>(elementType(), graphModel, _invert);
}
