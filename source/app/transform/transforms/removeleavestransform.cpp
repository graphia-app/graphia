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

#include "removeleavestransform.h"

#include "app/transform/transformedgraph.h"

#include "shared/attributes/valuetype.h"

#include <vector>
#include <cstddef>
#include <cstdint>

using namespace Qt::Literals::StringLiterals;

static void removeLeaves(TransformedGraph& target, Progressable& progressable, size_t limit = 0)
{
    const bool unlimited = (limit == 0);

    // Hoist this out of the main loop, to avoid the alloc cost between passes
    std::vector<NodeId> removees;

    for(size_t i = 0; unlimited || i < limit; i++)
    {
        for(const auto nodeId : target.nodeIds())
        {
            if(target.typeOf(nodeId) == MultiElementType::Tail)
                continue;

            if(target.nodeById(nodeId).degree() <= 1)
            {
                const auto mergedNodeIds = target.mergedNodeIdsForNodeId(nodeId);
                removees.insert(removees.end(), mergedNodeIds.begin(), mergedNodeIds.end());
            }
        }

        if(removees.empty())
            break;

        uint64_t progress = 0;
        for(const auto nodeId : removees)
        {
            target.mutableGraph().removeNode(nodeId);
            progressable.setProgress(static_cast<int>((progress++ * 100u) /
                static_cast<uint64_t>(target.numNodes())));
        }
        progressable.setProgress(-1);

        removees.clear();

        // Do a manual update so that things are up-to-date for the next pass
        target.update();
    }
}
void RemoveLeavesTransform::apply(TransformedGraph& target)
{
    setPhase(QObject::tr("Leaf Removal"));

    const auto limit = static_cast<size_t>(std::get<IntType>(config().parameterByName(u"Limit"_s)->_value));
    removeLeaves(target, *this, limit);
}

void RemoveBranchesTransform::apply(TransformedGraph& target)
{
    setPhase(QObject::tr("Branch Removal"));

    removeLeaves(target, *this);
}

std::unique_ptr<GraphTransform> RemoveLeavesTransformFactory::create(GraphModel&, const GraphTransformConfig&) const
{
    return std::make_unique<RemoveLeavesTransform>();
}

std::unique_ptr<GraphTransform> RemoveBranchesTransformFactory::create(GraphModel&, const GraphTransformConfig&) const
{
    return std::make_unique<RemoveBranchesTransform>();
}
