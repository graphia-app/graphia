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

#include "componentmanager.h"

#include "shared/utils/thread.h"
#include "shared/graph/elementid_debug.h"

#include "graph.h"
#include "graphcomponent.h"

#include <QDebug>

#include <algorithm>
#include <chrono>
#include <iterator>
#include <tuple>
#include <utility>
#include <vector>

// clazy interprets calls to ComponentFlags and capturing lambdas as
// comparisons that skip members -- probably a bug in clazy
// clazy:excludeall=compare-member-check

namespace
{
class ComponentFlags
{
public:
    ComponentFlags(size_t capacity, const ComponentIdSet& componentIds) :
        _flags(capacity)
    {
        for(const auto componentId : componentIds)
            _flags.at(static_cast<size_t>(componentId)) = true;
    }

    bool operator()(ComponentId componentId) const
    {
        return !componentId.isNull() && _flags.at(static_cast<size_t>(componentId));
    }

private:
    std::vector<bool> _flags;
};
} // namespace

ComponentManager::ComponentManager(Graph& graph,
                                   const NodeConditionFn& nodeFilter,
                                   const EdgeConditionFn& edgeFilter) :
    _nextComponentId(0),
    _nodesComponentId(graph),
    _edgesComponentId(graph),
    _debug(qEnvironmentVariableIntValue("COMPONENTS_DEBUG"))
{
    // Ignore all multi-elements
    addNodeFilter([&graph](NodeId nodeId) { return graph.typeOf(nodeId) == MultiElementType::Tail; });
    addEdgeFilter([&graph](EdgeId edgeId) { return graph.typeOf(edgeId) == MultiElementType::Tail; });

    if(nodeFilter)
        addNodeFilter(nodeFilter);

    if(edgeFilter)
        addEdgeFilter(edgeFilter);

    connect(&graph, &Graph::graphChanged, this, &ComponentManager::onGraphChanged, Qt::DirectConnection);

    graph.update();
    update(&graph);
}

ComponentManager::~ComponentManager()
{
    // Let the ComponentArrays know that we're going away
    for(auto* componentArray : _componentArrays)
        componentArray->invalidate();
}

ComponentIdSet ComponentManager::assignConnectedElementsComponentId(const Graph* graph,
        NodeId rootId, ComponentId componentId,
        NodeArray<ComponentId>& nodesComponentId,
        EdgeArray<ComponentId>& edgesComponentId)
{
    std::vector<NodeId> nodeIds{rootId};
    ComponentIdSet oldComponentIdsAffected;
    ComponentId previousOldComponentId;

    for(const auto mergedNodeId : graph->mergedNodeIdsForNodeId(rootId))
        nodesComponentId[mergedNodeId] = componentId;

    for(size_t head = 0; head < nodeIds.size(); head++)
    {
        const auto nodeId = nodeIds.at(head);

        // Neighbouring nodes mostly share an old component
        const auto oldComponentId = _nodesComponentId.at(nodeId);
        if(oldComponentId != previousOldComponentId)
        {
            oldComponentIdsAffected.insert(oldComponentId);
            previousOldComponentId = oldComponentId;
        }

        for(const auto edgeId : graph->edgeIdsForNodeId(nodeId))
        {
            // Already reached from its other end
            if(edgesComponentId[edgeId] == componentId)
                continue;

            if(edgeIdFiltered(edgeId))
                continue;

            for(const auto mergedEdgeId : graph->mergedEdgeIdsForEdgeId(edgeId))
                edgesComponentId[mergedEdgeId] = componentId;

            const auto oppositeNodeId = graph->edgeById(edgeId).oppositeId(nodeId);

            if(nodesComponentId[oppositeNodeId] != componentId)
            {
                nodeIds.push_back(oppositeNodeId);
                for(const auto mergedNodeId : graph->mergedNodeIdsForNodeId(oppositeNodeId))
                    nodesComponentId[mergedNodeId] = componentId;
            }
        }
    }

    // We don't count nodes that haven't yet been assigned a component
    oldComponentIdsAffected.erase(ComponentId());

    return oldComponentIdsAffected;
}

void ComponentManager::insertComponentArray(IGraphArray* componentArray)
{
    const std::unique_lock<std::mutex> lock(_componentArraysMutex);
    _componentArrays.insert(componentArray);
}

void ComponentManager::eraseComponentArray(IGraphArray* componentArray)
{
    const std::unique_lock<std::mutex> lock(_componentArraysMutex);
    _componentArrays.erase(componentArray);
}

void ComponentManager::update(const Graph* graph)
{
    if(_debug > 0) qDebug() << "ComponentManager::update begins" << this;

    std::unique_lock<std::recursive_mutex> lock(_updateMutex);

    ComponentIdMap<ComponentIdSet> splitComponents;
    ComponentIdSet splitComponentIds;
    ComponentIdMap<ComponentIdSet> mergedComponents;
    ComponentIdSet mergedComponentIds;
    ComponentIdSet componentIds;

    NodeArray<ComponentId> newNodesComponentId(*graph);
    EdgeArray<ComponentId> newEdgesComponentId(*graph);

    // Search for mergers and splitters
    for(const auto nodeId : graph->nodeIds())
    {
        if(nodeIdFiltered(nodeId))
            continue;

        const auto oldComponentId = _nodesComponentId[nodeId];

        if(newNodesComponentId[nodeId].isNull() && !oldComponentId.isNull())
        {
            if(componentIds.contains(oldComponentId))
            {
                // We have already used this ID so this is a component that has split
                const auto newComponentId = generateComponentId();
                componentIds.insert(newComponentId);
                assignConnectedElementsComponentId(graph, nodeId, newComponentId,
                                                   newNodesComponentId, newEdgesComponentId);

                queueGraphComponentUpdate(graph, oldComponentId);
                queueGraphComponentUpdate(graph, newComponentId);

                splitComponents[oldComponentId].insert(oldComponentId);
                splitComponents[oldComponentId].insert(newComponentId);
                splitComponentIds.insert(newComponentId);
            }
            else
            {
                componentIds.insert(oldComponentId);
                auto componentIdsAffected = assignConnectedElementsComponentId(graph, nodeId, oldComponentId,
                                                                               newNodesComponentId, newEdgesComponentId);
                queueGraphComponentUpdate(graph, oldComponentId);

                if(componentIdsAffected.size() > 1)
                {
                    // More than one old component IDs were observed so components have merged
                    mergedComponents[oldComponentId].insert(componentIdsAffected.begin(), componentIdsAffected.end());
                    componentIdsAffected.erase(oldComponentId);
                    mergedComponentIds.insert(componentIdsAffected.begin(), componentIdsAffected.end());
                }
            }
        }
    }

    // Search for entirely new components
    for(const auto nodeId : graph->nodeIds())
    {
        if(nodeIdFiltered(nodeId))
            continue;

        if(newNodesComponentId[nodeId].isNull() && _nodesComponentId[nodeId].isNull())
        {
            const auto newComponentId = generateComponentId();
            componentIds.insert(newComponentId);
            assignConnectedElementsComponentId(graph, nodeId, newComponentId, newNodesComponentId, newEdgesComponentId);
            queueGraphComponentUpdate(graph, newComponentId);
        }
    }

    // Resize the component arrays
    for(auto* componentArray : _componentArrays)
        componentArray->resize(componentArrayCapacity());

    // Search for added or removed components
    ComponentIdSet componentIdsToBeAdded;
    ComponentIdSet componentIdsToBeRemoved;

    std::ranges::set_difference(componentIds, _componentIdsSet,
        std::inserter(componentIdsToBeAdded, componentIdsToBeAdded.begin()));
    std::ranges::set_difference(_componentIdsSet, componentIds,
        std::inserter(componentIdsToBeRemoved, componentIdsToBeRemoved.begin()));

    const ComponentFlags isAdded(componentArrayCapacity(), componentIdsToBeAdded);
    const ComponentFlags isRemoved(componentArrayCapacity(), componentIdsToBeRemoved);
    const ComponentFlags isSplit(componentArrayCapacity(), splitComponentIds);
    const ComponentFlags isMerged(componentArrayCapacity(), mergedComponentIds);

    // The elements of a component that is added or removed whole are not signalled individually
    const auto addedWhole = [&](ComponentId componentId)
    {
        return isAdded(componentId) && !isSplit(componentId);
    };

    const auto removedWhole = [&](ComponentId componentId)
    {
        return isRemoved(componentId) && !isMerged(componentId);
    };

    // Find nodes and edges that have been added or removed
    std::vector<std::pair<ComponentId, NodeId>> nodeIdAdds;
    std::vector<std::pair<ComponentId, EdgeId>> edgeIdAdds;
    std::vector<std::pair<ComponentId, NodeId>> nodeIdRemoves;
    std::vector<std::pair<ComponentId, EdgeId>> edgeIdRemoves;
    std::vector<std::tuple<NodeId, ComponentId, ComponentId>> nodeIdMoves;
    std::vector<std::tuple<EdgeId, ComponentId, ComponentId>> edgeIdMoves;

    const auto maxNumNodes = static_cast<int>(std::max(_nodesComponentId.size(), newNodesComponentId.size()));
    for(NodeId nodeId(0); nodeId < maxNumNodes; ++nodeId)
    {
        const auto oldComponentId = _nodesComponentId[nodeId];
        const auto newComponentId = newNodesComponentId[nodeId];

        if(oldComponentId == newComponentId)
            continue;

        if(oldComponentId.isNull() && !newComponentId.isNull() && !addedWhole(newComponentId))
            nodeIdAdds.emplace_back(newComponentId, nodeId);
        else if(!oldComponentId.isNull() && newComponentId.isNull() && !removedWhole(oldComponentId))
            nodeIdRemoves.emplace_back(oldComponentId, nodeId);
        else if(!oldComponentId.isNull() && !newComponentId.isNull())
        {
            if(!isRemoved(oldComponentId) && !isAdded(newComponentId))
                nodeIdMoves.emplace_back(nodeId, oldComponentId, newComponentId);
            else if(isRemoved(oldComponentId) && isAdded(newComponentId) && !addedWhole(newComponentId))
                nodeIdAdds.emplace_back(newComponentId, nodeId);
        }
    }

    const auto maxNumEdges = static_cast<int>(std::max(_edgesComponentId.size(), newEdgesComponentId.size()));
    for(EdgeId edgeId(0); edgeId < maxNumEdges; ++edgeId)
    {
        const auto oldComponentId = _edgesComponentId[edgeId];
        const auto newComponentId = newEdgesComponentId[edgeId];

        if(oldComponentId == newComponentId)
            continue;

        if(oldComponentId.isNull() && !newComponentId.isNull() && !addedWhole(newComponentId))
            edgeIdAdds.emplace_back(newComponentId, edgeId);
        else if(!oldComponentId.isNull() && newComponentId.isNull() && !removedWhole(oldComponentId))
            edgeIdRemoves.emplace_back(oldComponentId, edgeId);
        else if(!oldComponentId.isNull() && !newComponentId.isNull())
        {
            if(!isRemoved(oldComponentId) && !isAdded(newComponentId))
                edgeIdMoves.emplace_back(edgeId, oldComponentId, newComponentId);
            else if(isRemoved(oldComponentId) && isAdded(newComponentId) && !addedWhole(newComponentId))
                edgeIdAdds.emplace_back(newComponentId, edgeId);
        }
    }

    // In the case where nodes move from one component to another, a merge
    // is potentially falsely detected, so check that the merges have
    // corresponding removes, erasing them if they don't
    for(auto& [merger, mergees] : mergedComponents)
    {
        std::erase_if(mergees, [&](const auto& componentId)
        {
            // NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage)
            return !componentIdsToBeRemoved.contains(componentId) && componentId != merger;
        });
    }

    std::erase_if(mergedComponents, [](const auto& m) { return m.second.size() <= 1; });
    std::erase_if(mergedComponentIds, [&](const auto& componentId)
    {
        return !componentIdsToBeRemoved.contains(componentId);
    });

    // Notify all the merges
    for(auto& mergee : mergedComponents)
    {
        if(_debug > 0) qDebug() << "componentsWillMerge" << mergee.second << "->" << mergee.first;
        emit componentsWillMerge(graph, ComponentMergeSet(std::move(mergee.second), mergee.first));
    }

    // Removed components
    for(const auto componentId : componentIdsToBeRemoved)
    {
        Q_ASSERT(!componentId.isNull());
        if(_debug > 0) qDebug() << "componentWillBeRemoved" << componentId;
        const bool hasMerged = mergedComponentIds.contains(componentId);
        emit componentWillBeRemoved(graph, componentId, hasMerged);

        _componentIdsSet.erase(componentId);
        removeGraphComponent(componentId);
    }

    _componentIds.clear();
    std::ranges::copy(_componentIdsSet, std::back_inserter(_componentIds));

    shrinkComponentsArrayToFit();

    _nodesComponentId = std::move(newNodesComponentId);
    _edgesComponentId = std::move(newEdgesComponentId);

    updateGraphComponents(graph);

    _updatesRequired.clear();

    std::ranges::copy(componentIdsToBeAdded, std::back_inserter(_componentIds));
    std::ranges::copy(componentIdsToBeAdded, std::inserter(_componentIdsSet, _componentIdsSet.begin()));

    std::vector<size_t> componentSizes(componentArrayCapacity());
    for(const auto componentId : _componentIds)
        componentSizes.at(static_cast<size_t>(componentId)) = componentFor(componentId)->numNodes();

    std::ranges::stable_sort(_componentIds,
    [&componentSizes](auto a, auto b)
    {
        const auto sizeA = componentSizes.at(static_cast<size_t>(a));
        const auto sizeB = componentSizes.at(static_cast<size_t>(b));

        if(sizeA == sizeB)
            return a < b;

        return sizeA > sizeB;
    });

    lock.unlock();

    // Notify all the new components
    for(const auto componentId : componentIdsToBeAdded)
    {
        Q_ASSERT(!componentId.isNull());
        if(_debug > 0) qDebug() << "componentAdded" << componentId;
        const bool hasSplit = splitComponentIds.contains(componentId);
        emit componentAdded(graph, componentId, hasSplit);
    }

    // Notify all the splits
    for(auto& splitee : splitComponents)
    {
        if(_debug > 0) qDebug() << "componentSplit" << splitee.first << "->" << splitee.second;
        emit componentSplit(graph, ComponentSplitSet(splitee.first, std::move(splitee.second)));
    }

    // Notify node adds and removes, grouped by component
    std::ranges::sort(nodeIdAdds);
    for(auto [componentId, nodeId] : nodeIdAdds)
        emit nodeAddedToComponent(graph, nodeId, componentId);

    std::ranges::sort(edgeIdAdds);
    for(auto [componentId, edgeId] : edgeIdAdds)
        emit edgeAddedToComponent(graph, edgeId, componentId);

    std::ranges::sort(nodeIdRemoves);
    for(auto [componentId, nodeId] : nodeIdRemoves)
        emit nodeRemovedFromComponent(graph, nodeId, componentId);

    std::ranges::sort(edgeIdRemoves);
    for(auto [componentId, edgeId] : edgeIdRemoves)
        emit edgeRemovedFromComponent(graph, edgeId, componentId);

    for(auto [nodeId, oldComponentId, newComponentId] : nodeIdMoves)
        emit nodeMovedBetweenComponents(graph, nodeId, oldComponentId, newComponentId);

    for(auto [edgeId, oldComponentId, newComponentId] : edgeIdMoves)
        emit edgeMovedBetweenComponents(graph, edgeId, oldComponentId, newComponentId);

    if(_debug > 1)
    {
        qDebug() << "ComponentIds:" << _componentIdsSet;

        for(const auto componentId : _componentIds)
            qDebug() << componentId << componentFor(componentId)->nodeIds();
    }

    if(_debug > 0) qDebug() << "ComponentManager::update ends" << this << _componentIdsSet;
}

ComponentId ComponentManager::generateComponentId()
{
    ComponentId newComponentId;

    if(!_vacatedComponentIdQueue.empty())
    {
        newComponentId = _vacatedComponentIdQueue.front();
        _vacatedComponentIdQueue.pop();
    }
    else
        newComponentId = _nextComponentId++;

    return newComponentId;
}

void ComponentManager::queueGraphComponentUpdate(const Graph* graph, ComponentId componentId)
{
    _updatesRequired.insert(componentId);

    if(componentFor(componentId) == nullptr)
    {
        auto graphComponent = std::make_unique<GraphComponent>(graph);
        setComponentFor(componentId, std::move(graphComponent));
    }
}

void ComponentManager::updateGraphComponents(const Graph* graph)
{
    const ComponentFlags updateRequired(componentArrayCapacity(), _updatesRequired);

    for(const auto componentId : _componentIds)
    {
        if(updateRequired(componentId))
        {
            auto* graphComponent = componentFor(componentId);

            graphComponent->_nodeIds.clear();
            graphComponent->_edgeIds.clear();
        }
    }

    for(const auto nodeId : graph->nodeIds())
    {
        if(nodeIdFiltered(nodeId))
            continue;

        const auto componentId = _nodesComponentId[nodeId];

        if(updateRequired(componentId))
            componentFor(componentId)->_nodeIds.push_back(nodeId);
    }

    for(const auto edgeId : graph->edgeIds())
    {
        if(edgeIdFiltered(edgeId))
            continue;

        const auto componentId = _edgesComponentId[edgeId];

        if(updateRequired(componentId))
            componentFor(componentId)->_edgeIds.push_back(edgeId);
    }
}

void ComponentManager::removeGraphComponent(ComponentId componentId)
{
    if(componentFor(componentId) != nullptr)
    {
        setComponentFor(componentId, nullptr);
        _vacatedComponentIdQueue.push(componentId);
        _updatesRequired.erase(componentId);
    }
}

GraphComponent* ComponentManager::componentFor(ComponentId componentId)
{
    Q_ASSERT(!componentId.isNull());

    const auto index = static_cast<size_t>(componentId);

    if(index >= _components.size())
        return nullptr;

    return _components.at(index).get();
}

const GraphComponent* ComponentManager::componentFor(ComponentId componentId) const
{
    Q_ASSERT(!componentId.isNull());

    const auto index = static_cast<size_t>(componentId);

    if(index >= _components.size())
        return nullptr;

    return _components.at(index).get();
}

void ComponentManager::setComponentFor(ComponentId componentId, std::unique_ptr<GraphComponent> graphComponent)
{
    Q_ASSERT(!componentId.isNull());

    const auto index = static_cast<size_t>(componentId);
    if(graphComponent != nullptr && index >= _components.size())
    {
        const size_t newSize = index > 0 ? index * 2 : 1;
        _components.resize(newSize);
    }

    _components.at(index) = std::move(graphComponent);
}

void ComponentManager::shrinkComponentsArrayToFit()
{
    if(_components.empty())
        return;

    size_t newSize = _components.size();

    while(newSize > 0 && _components.at(newSize - 1) == nullptr)
        newSize--;

    _components.resize(newSize);
}

void ComponentManager::onGraphChanged(const Graph* graph, bool changeOccurred)
{
    if(_enabled && changeOccurred)
        update(graph);
}

namespace
{
template<typename T> class unique_lock_with_warning
{
public:
    unique_lock_with_warning() = default;
    unique_lock_with_warning(unique_lock_with_warning&&) noexcept = default;
    unique_lock_with_warning(const unique_lock_with_warning&) = delete;
    unique_lock_with_warning& operator=(unique_lock_with_warning&&) noexcept = default;
    unique_lock_with_warning& operator=(const unique_lock_with_warning&) = delete;

    explicit unique_lock_with_warning(T& mutex) :
        _lock(mutex, std::defer_lock)
    {
        const int MIN_WARNING_MILLISECONDS = 100;
        const std::chrono::time_point<std::chrono::system_clock> start = std::chrono::system_clock::now();

        if(!_lock.try_lock())
        {
            _lock.lock();

            const std::chrono::time_point<std::chrono::system_clock> end = std::chrono::system_clock::now();
            const auto timeToAcquireLock = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();

            if(timeToAcquireLock > MIN_WARNING_MILLISECONDS)
            {
                qWarning() << "WARNING: thread" << u::currentThreadName() <<
                              "was blocked for" << timeToAcquireLock << "ms";
            }
        }
    }

    ~unique_lock_with_warning()
    {
        if(_lock.owns_lock())
            _lock.unlock();
    }

private:
    std::unique_lock<T> _lock;
};
} // namespace

const std::vector<ComponentId>& ComponentManager::componentIds() const
{
    const unique_lock_with_warning<std::recursive_mutex> lock(_updateMutex);

    return _componentIds;
}

bool ComponentManager::containsComponentId(ComponentId componentId) const
{
    const unique_lock_with_warning<std::recursive_mutex> lock(_updateMutex);

    return _componentIdsSet.contains(componentId);
}

const GraphComponent* ComponentManager::componentById(ComponentId componentId) const
{
    const unique_lock_with_warning<std::recursive_mutex> lock(_updateMutex);

    const auto* component = componentFor(componentId);
    Q_ASSERT(component != nullptr);

    return component;
}

ComponentId ComponentManager::componentIdOfNode(NodeId nodeId) const
{
    if(nodeId.isNull())
        return {};

    const unique_lock_with_warning<std::recursive_mutex> lock(_updateMutex);

    auto componentId = _nodesComponentId.at(nodeId);
    if(_componentIdsSet.contains(componentId))
        return componentId;

    if(_debug > 0) qDebug() << "Can't find componentId of nodeId" << nodeId;
    return {};
}

ComponentId ComponentManager::componentIdOfEdge(EdgeId edgeId) const
{
    if(edgeId.isNull())
        return {};

    const unique_lock_with_warning<std::recursive_mutex> lock(_updateMutex);

    auto componentId = _edgesComponentId.at(edgeId);
    if(_componentIdsSet.contains(componentId))
        return componentId;

    if(_debug > 0) qDebug() << "Can't find componentId of edgeId" << edgeId;
    return {};
}

