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

#include "spanningtreetransform.h"

#include "app/transform/transformedgraph.h"

#include "app/graph/componentmanager.h"
#include "app/graph/graphcomponent.h"

#include <cstddef>
#include <cstdint>
#include <vector>

using namespace Qt::Literals::StringLiterals;

void SpanningTreeTransform::apply(TransformedGraph& target)
{
    const bool dfs = config().parameterHasValue(u"TraversalOrder"_s, u"DepthFirst"_s);

    setPhase(QObject::tr("Spanning Tree"));
    setProgress(-1);

    EdgeArray<bool> removees(target, true);
    NodeArray<bool> visitedNodes(target, false);

    const ComponentManager componentManager(target);

    struct S
    {
        NodeId _nodeId;
        EdgeId _edgeId;
    };

    std::vector<S> routes;

    for(const auto componentId : componentManager.componentIds())
    {
        routes.clear();
        size_t head = 0;

        routes.push_back( // clazy:exclude=reserve-candidates
            {._nodeId = componentManager.componentById(componentId)->nodeIds().at(0), ._edgeId = {}});

        while(head < routes.size())
        {
            S route;

            if(dfs)
            {
                route = routes.back();
                routes.pop_back();
            }
            else
                route = routes.at(head++);

            const auto nodeId = route._nodeId;
            const auto traversedEdgeId = route._edgeId;

            if(visitedNodes.get(nodeId))
                continue;

            visitedNodes.set(nodeId, true);

            if(!traversedEdgeId.isNull())
                removees.set(traversedEdgeId, false);

            for(const auto edgeId : target.nodeById(nodeId).edgeIds())
            {
                const auto oppositeId = target.edgeById(edgeId).oppositeId(nodeId);

                if(!visitedNodes.get(oppositeId))
                    routes.push_back({._nodeId = oppositeId, ._edgeId = edgeId});
            }
        }
    }

    uint64_t progress = 0;

    for(const auto& edgeId : target.edgeIds())
    {
        if(removees.get(edgeId))
            target.mutableGraph().removeEdge(edgeId);

        setProgress(static_cast<int>((progress++ * 100u) /
            static_cast<uint64_t>(target.numEdges())));
    }

    setProgress(-1);
}

std::unique_ptr<GraphTransform> SpanningTreeTransformFactory::create(GraphModel&, const GraphTransformConfig&) const
{
    return std::make_unique<SpanningTreeTransform>();
}
