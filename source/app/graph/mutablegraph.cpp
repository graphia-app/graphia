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

#include "mutablegraph.h"

#include "componentmanager.h"
#include "graphcomponent.h"

#include <QtGlobal>

#include <algorithm>
#include <iterator>

MutableGraph::MutableGraph(const MutableGraph& other)
{
    clone(other);
}

MutableGraph::~MutableGraph()
{
    // Ensure no transactions are in progress
    const std::unique_lock<std::mutex> lock(_mutex);
}

void MutableGraph::clear()
{
    beginTransaction();

    const bool changed = numNodes() > 0;

    for(const auto nodeId : nodeIds())
        removeNode(nodeId);

    _updateRequired = true;
    endTransaction(changed);

    // Removing all the nodes should remove all the edges
    Q_ASSERT(numEdges() == 0);

    _n.clear();
    _n.resize(0);
    _e.clear();
    _e.resize(0);

    Graph::clear();
}

const std::vector<NodeId>& MutableGraph::nodeIds() const
{
    return _nodeIds;
}

size_t MutableGraph::numNodes() const
{
    return _nodeIds.size();
}

// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
const Node& MutableGraph::nodeById(NodeId nodeId) const
{
    Q_ASSERT(_n._nodeIdsInUse.at(static_cast<size_t>(nodeId)));
    return _n._nodes[static_cast<size_t>(nodeId)];
}

bool MutableGraph::containsNodeId(NodeId nodeId) const
{
    return !nodeId.isNull() &&
        static_cast<size_t>(nodeId) < static_cast<size_t>(_n._nodeIdsInUse.size()) &&
        _n._nodeIdsInUse[static_cast<size_t>(nodeId)];
}

MultiElementType MutableGraph::typeOf(NodeId nodeId) const
{
    return _n._mergedNodeIds.typeOf(nodeId);
}

ConstNodeIdDistinctSet MutableGraph::mergedNodeIdsForNodeId(NodeId nodeId) const
{
    return {nodeId, &_n._mergedNodeIds};
}

int MutableGraph::multiplicityOf(NodeId nodeId) const
{
    return _n._multiplicities[static_cast<size_t>(nodeId)];
}
// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

std::vector<EdgeId> MutableGraph::edgeIdsBetween(NodeId nodeIdA, NodeId nodeIdB) const
{
    std::vector<EdgeId> edgeIds;

    const auto it = _e._connections.find(UndirectedEdge(nodeIdA, nodeIdB));
    if(it != _e._connections.end())
    {
        const ConstEdgeIdDistinctSet edgeIdDistinctSet(it->second, &_e._mergedEdgeIds);
        std::ranges::copy(edgeIdDistinctSet, std::back_inserter(edgeIds));
    }

    return edgeIds;
}

EdgeId MutableGraph::firstEdgeIdBetween(NodeId nodeIdA, NodeId nodeIdB) const
{
    const auto connection = _e._connections.find(UndirectedEdge(nodeIdA, nodeIdB));

    if(connection == _e._connections.end())
        return {};

    return connection->second;
}

bool MutableGraph::edgeExistsBetween(NodeId nodeIdA, NodeId nodeIdB) const
{
    return !firstEdgeIdBetween(nodeIdA, nodeIdB).isNull();
}

bool MutableGraph::nodeHasLoop(NodeId nodeId) const
{
    return edgeExistsBetween(nodeId, nodeId);
}

NodeId MutableGraph::addNode()
{
    if(!_unusedNodeIds.empty())
    {
        const auto unusedNodeId = _unusedNodeIds.back();
        _unusedNodeIds.pop_back();

        return addNode(unusedNodeId);
    }

    return addNode(nextNodeId());
}

// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
Node& MutableGraph::nodeBy(NodeId nodeId)
{
    return _n._nodes[static_cast<size_t>(nodeId)];
}

const Node& MutableGraph::nodeBy(NodeId nodeId) const
{
    return _n._nodes[static_cast<size_t>(nodeId)];
}

void MutableGraph::claimNodeId(NodeId nodeId)
{
    _n._nodeIdsInUse[static_cast<size_t>(nodeId)] = true;
}

void MutableGraph::releaseNodeId(NodeId nodeId)
{
    _n._nodeIdsInUse[static_cast<size_t>(nodeId)] = false;
}

Edge& MutableGraph::edgeBy(EdgeId edgeId)
{
    return _e._edges[static_cast<size_t>(edgeId)];
}

const Edge& MutableGraph::edgeBy(EdgeId edgeId) const
{
    return _e._edges[static_cast<size_t>(edgeId)];
}

void MutableGraph::claimEdgeId(EdgeId edgeId)
{
    _e._edgeIdsInUse[static_cast<size_t>(edgeId)] = true;
}

void MutableGraph::releaseEdgeId(EdgeId edgeId)
{
    _e._edgeIdsInUse[static_cast<size_t>(edgeId)] = false;
}
// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

void MutableGraph::reserveNodeId(NodeId nodeId)
{
    if(nodeId < nextNodeId())
        return;

    auto unusedNodeId = nextNodeId();

    Graph::reserveNodeId(nodeId);
    _n.resize(static_cast<size_t>(nextNodeId()));

    while(unusedNodeId < nodeId)
        _unusedNodeIds.push_back(unusedNodeId++);
}

NodeId MutableGraph::addNode(NodeId nodeId)
{
    Q_ASSERT(!nodeId.isNull());

    beginTransaction();

    // The requested ID is not available or is out of range, so resize and append
    if(nodeId >= nextNodeId() || containsNodeId(nodeId))
    {
        nodeId = nextNodeId();
        reserveNodeId(nodeId);
    }

    claimNodeId(nodeId);
    auto& node = nodeBy(nodeId);
    node._id = nodeId;
    node._inEdgeIds.setCollection(&_e._inEdgeIdsCollection);
    node._outEdgeIds.setCollection(&_e._outEdgeIdsCollection);

    emit nodeAdded(this, nodeId);
    _updateRequired = true;
    endTransaction();

    return nodeId;
}

NodeId MutableGraph::addNode(const INode& node)
{
    return addNode(node.id());
}

void MutableGraph::removeNode(NodeId nodeId)
{
    Q_ASSERT(containsNodeId(nodeId));

    beginTransaction();

    // Remove all edges that touch this node
    for(const auto edgeId : inEdgeIdsForNodeId(nodeId).copy())
        removeEdge(edgeId);

    // ...do in and out separately in case an edge is in both
    for(const auto edgeId : outEdgeIdsForNodeId(nodeId).copy())
        removeEdge(edgeId);

    _n._mergedNodeIds.remove({}, nodeId);

    releaseNodeId(nodeId);
    _unusedNodeIds.push_back(nodeId);

    emit nodeRemoved(this, nodeId);
    _updateRequired = true;
    endTransaction();
}

const std::vector<EdgeId>& MutableGraph::edgeIds() const
{
    return _edgeIds;
}

size_t MutableGraph::numEdges() const
{
    return _edgeIds.size();
}

// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
const Edge& MutableGraph::edgeById(EdgeId edgeId) const
{
    Q_ASSERT(containsEdgeId(edgeId));
    return _e._edges[static_cast<size_t>(edgeId)];
}

bool MutableGraph::containsEdgeId(EdgeId edgeId) const
{
    return !edgeId.isNull() &&
        static_cast<size_t>(edgeId) < static_cast<size_t>(_e._edgeIdsInUse.size()) &&
        _e._edgeIdsInUse[static_cast<size_t>(edgeId)];
}

MultiElementType MutableGraph::typeOf(EdgeId edgeId) const
{
    return _e._mergedEdgeIds.typeOf(edgeId);
}

ConstEdgeIdDistinctSet MutableGraph::mergedEdgeIdsForEdgeId(EdgeId edgeId) const
{
    return {edgeId, &_e._mergedEdgeIds};
}

int MutableGraph::multiplicityOf(EdgeId edgeId) const
{
    return _e._multiplicities[static_cast<size_t>(edgeId)];
}
// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

EdgeIdDistinctSets MutableGraph::edgeIdsForNodeId(NodeId nodeId) const
{
    EdgeIdDistinctSets set;
    const auto& node = nodeBy(nodeId);

    set.add(node._inEdgeIds);
    set.add(node._outEdgeIds);

    return set;
}

EdgeIdDistinctSet MutableGraph::inEdgeIdsForNodeId(NodeId nodeId) const
{
    return nodeBy(nodeId)._inEdgeIds;
}

EdgeIdDistinctSet MutableGraph::outEdgeIdsForNodeId(NodeId nodeId) const
{
    return nodeBy(nodeId)._outEdgeIds;
}

EdgeId MutableGraph::addEdge(NodeId sourceId, NodeId targetId)
{
    if(!_unusedEdgeIds.empty())
    {
        const auto unusedEdgeId = _unusedEdgeIds.back();
        _unusedEdgeIds.pop_back();

        return addEdge(unusedEdgeId, sourceId, targetId);
    }

    return addEdge(nextEdgeId(), sourceId, targetId);
}

void MutableGraph::reserveEdgeId(EdgeId edgeId)
{
    if(edgeId < nextEdgeId())
        return;

    auto unusedEdgeId = nextEdgeId();

    Graph::reserveEdgeId(edgeId);
    _e.resize(static_cast<size_t>(nextEdgeId()));

    while(unusedEdgeId < edgeId)
        _unusedEdgeIds.push_back(unusedEdgeId++);
}

NodeId MutableGraph::mergeNodes(NodeId nodeIdA, NodeId nodeIdB)
{
    return _n._mergedNodeIds.add(nodeIdA, nodeIdB);
}

NodeId MutableGraph::mergeNodes(const std::vector<NodeId>& nodeIds)
{
    auto setId = *std::ranges::min_element(nodeIds);

    for(const auto nodeId : nodeIds)
        _n._mergedNodeIds.add(setId, nodeId);

    return setId;
}

EdgeId MutableGraph::addEdge(EdgeId edgeId, NodeId sourceId, NodeId targetId)
{
    Q_ASSERT(!edgeId.isNull());
    Q_ASSERT(_n._nodeIdsInUse.at(static_cast<size_t>(sourceId)));
    Q_ASSERT(_n._nodeIdsInUse.at(static_cast<size_t>(targetId)));

    beginTransaction();

    // The requested ID is not available or is out of range, so resize and append
    if(edgeId >= nextEdgeId() || containsEdgeId(edgeId))
    {
        edgeId = nextEdgeId();
        reserveEdgeId(edgeId);
    }

    claimEdgeId(edgeId);
    auto& edge = edgeBy(edgeId);
    edge._id = edgeId;
    edge._sourceId = sourceId;
    edge._targetId = targetId;

    nodeBy(sourceId)._outEdgeIds.add(edgeId);
    nodeBy(targetId)._inEdgeIds.add(edgeId);

    auto& connectionHead = _e._connections[UndirectedEdge(sourceId, targetId)];
    connectionHead = _e._mergedEdgeIds.add(connectionHead, edgeId);

    emit edgeAdded(this, edgeId);
    _updateRequired = true;
    endTransaction();

    return edgeId;
}

EdgeId MutableGraph::addEdge(const IEdge& edge)
{
    return addEdge(edge.id(), edge.sourceId(), edge.targetId());
}

void MutableGraph::removeEdge(EdgeId edgeId)
{
    Q_ASSERT(containsEdgeId(edgeId));

    beginTransaction();

    // Remove all node references to this edge
    const auto& edge = edgeBy(edgeId);

    nodeBy(edge.sourceId())._outEdgeIds.remove(edgeId);
    nodeBy(edge.targetId())._inEdgeIds.remove(edgeId);

    const auto it = _e._connections.find(UndirectedEdge(edge.sourceId(), edge.targetId()));
    Q_ASSERT(it != _e._connections.end() && !it->second.isNull());
    it->second = _e._mergedEdgeIds.remove(it->second, edgeId);

    // A null head means there is nothing between the two nodes any more
    if(it->second.isNull())
        _e._connections.erase(it);

    releaseEdgeId(edgeId);
    _unusedEdgeIds.push_back(edgeId);

    emit edgeRemoved(this, edgeId);
    _updateRequired = true;
    endTransaction();
}

// Move the edges to connect to nodeId
template<typename C> static void moveEdgesTo(MutableGraph& graph, NodeId nodeId,
                                             const C& inEdgeIds,
                                             const C& outEdgeIds)
{
    // Don't bother emitting signals for edges that are moving
    const bool wasBlocked = graph.blockSignals(true);

    for(const auto edgeIdToMove : inEdgeIds)
    {
        const auto sourceId = graph.edgeById(edgeIdToMove).sourceId();
        graph.removeEdge(edgeIdToMove);
        graph.addEdge(edgeIdToMove, sourceId, nodeId);
    }

    for(const auto edgeIdToMove : outEdgeIds)
    {
        const auto targetId = graph.edgeById(edgeIdToMove).targetId();
        graph.removeEdge(edgeIdToMove);
        graph.addEdge(edgeIdToMove, nodeId, targetId);
    }

    graph.blockSignals(wasBlocked);
}

void MutableGraph::contractEdge(EdgeId edgeId)
{
    // Can't contract an edge that doesn't exist
    if(!containsEdgeId(edgeId))
        return;

    beginTransaction();

    const auto& edge = edgeById(edgeId);
    const auto sourceId = edge.sourceId();
    const auto targetId = edge.targetId();
    auto [nodeId, nodeIdToMerge] = std::minmax(sourceId, targetId);

    removeEdge(edgeId);
    moveEdgesTo(*this, nodeId,
        inEdgeIdsForNodeId(nodeIdToMerge).copy(),
        outEdgeIdsForNodeId(nodeIdToMerge).copy());
    mergeNodes(nodeId, nodeIdToMerge);

    _updateRequired = true;
    endTransaction();
}

void MutableGraph::contractEdges(const EdgeIdSet& edgeIds)
{
    if(edgeIds.empty())
        return;

    beginTransaction();

    // Divide into components, but ignore any edges that aren't being contracted,
    // so that each component represents a set of nodes that will be merged
    const ComponentManager componentManager(*this, nullptr,
    [&edgeIds](EdgeId edgeId)
    {
        return !edgeIds.contains(edgeId);
    });

    removeEdges(edgeIds);

    for(const auto componentId : componentManager.componentIds())
    {
        const auto* component = componentManager.componentById(componentId);

        // Nothing to contract
        if(component->numEdges() == 0)
            continue;

        const auto& nodeIds = component->nodeIds();
        const auto nodeId = *std::ranges::min_element(nodeIds);

        moveEdgesTo(*this, nodeId,
            inEdgeIdsForNodeIds(nodeIds).copy(),
            outEdgeIdsForNodeIds(nodeIds).copy());

        mergeNodes(nodeIds);
    }

    _updateRequired = true;
    endTransaction();
}

MutableGraph& MutableGraph::clone(const MutableGraph& other)
{
    beginTransaction();

    // Store the differences between the graphs
    const auto diff = diffTo(other);

    _n             = other._n;
    _nodeIds       = other._nodeIds;
    _unusedNodeIds = other._unusedNodeIds;
    Graph::reserveNodeId(other.largestNodeId());
    _n.resize(static_cast<size_t>(nextNodeId()));

    _e             = other._e;
    _edgeIds       = other._edgeIds;
    _unusedEdgeIds = other._unusedEdgeIds;
    Graph::reserveEdgeId(other.largestEdgeId());
    _e.resize(static_cast<size_t>(nextEdgeId()));

    // Reset collection pointers to collections in this
    for(auto& node : _n._nodes)
    {
        node._inEdgeIds.setCollection(&_e._inEdgeIdsCollection);
        node._outEdgeIds.setCollection(&_e._outEdgeIdsCollection);
    }

    // Signal all the changes based on the diff before we cloned
    for(const NodeId nodeId : diff._nodesAdded)
        emit nodeAdded(this, nodeId);

    for(const EdgeId edgeId : diff._edgesAdded)
        emit edgeAdded(this, edgeId);

    for(const EdgeId edgeId : diff._edgesRemoved)
        emit edgeRemoved(this, edgeId);

    for(const NodeId nodeId : diff._nodesRemoved)
        emit nodeRemoved(this, nodeId);

    _updateRequired = true;
    endTransaction(!diff.empty());

    return *this;
}

MutableGraph& MutableGraph::operator=(const MutableGraph& other)
{
    if(this == &other)
        return *this;

    clone(other);
    return *this;
}

MutableGraph::Diff MutableGraph::diffTo(const MutableGraph& other)
{
    MutableGraph::Diff diff;

    const auto maxNodeId = std::max(nextNodeId(), other.nextNodeId());
    for(NodeId nodeId(0); nodeId < maxNodeId; ++nodeId)
    {
        if(nodeId < nextNodeId() && nodeId < other.nextNodeId())
        {
            if(containsNodeId(nodeId) && !other.containsNodeId(nodeId))
                diff._nodesRemoved.push_back(nodeId);
            else if(!containsNodeId(nodeId) && other.containsNodeId(nodeId))
                diff._nodesAdded.push_back(nodeId);
        }
        else if(nodeId < nextNodeId() && containsNodeId(nodeId))
            diff._nodesRemoved.push_back(nodeId);
        else if(nodeId < other.nextNodeId() && other.containsNodeId(nodeId))
            diff._nodesAdded.push_back(nodeId);
    }

    const auto maxEdgeId = std::max(nextEdgeId(), other.nextEdgeId());
    for(EdgeId edgeId(0); edgeId < maxEdgeId; ++edgeId)
    {
        if(edgeId < nextEdgeId() && edgeId < other.nextEdgeId())
        {
            if(containsEdgeId(edgeId) && !other.containsEdgeId(edgeId))
                diff._edgesRemoved.push_back(edgeId);
            else if(!containsEdgeId(edgeId) && other.containsEdgeId(edgeId))
                diff._edgesAdded.push_back(edgeId);
        }
        else if(edgeId < nextEdgeId() && containsEdgeId(edgeId))
            diff._edgesRemoved.push_back(edgeId);
        else if(edgeId < other.nextEdgeId() && other.containsEdgeId(edgeId))
            diff._edgesAdded.push_back(edgeId);
    }

    return diff;
}

void MutableGraph::beginTransaction()
{
    if(_graphChangeDepth++ <= 0)
    {
        emit transactionWillBegin(this);
        _mutex.lock();
        _graphChangeOccurred = false;
        emit graphWillChange(this);
    }
}

void MutableGraph::endTransaction(bool graphChangeOccurred)
{
    _graphChangeOccurred = _graphChangeOccurred || graphChangeOccurred;

    Q_ASSERT(_graphChangeDepth > 0);
    if(--_graphChangeDepth <= 0)
    {
        update();
        emit graphChanged(this, _graphChangeOccurred);
        _mutex.unlock();
    }
}

bool MutableGraph::update()
{
    if(!_updateRequired)
        return false;

    _updateRequired = false;

    // NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
    _nodeIds.clear();
    _unusedNodeIds.clear();
    std::ranges::fill(_n._multiplicities, 0);
    for(NodeId nodeId(0); nodeId < nextNodeId(); ++nodeId)
    {
        if(containsNodeId(nodeId))
        {
            _nodeIds.emplace_back(nodeId);

            if(typeOf(nodeId) == MultiElementType::Head)
            {
                const auto& mergedNodeIds = mergedNodeIdsForNodeId(nodeId);
                const auto multiplicity = mergedNodeIds.size();
                for(const auto mergedNodeId : mergedNodeIds)
                    _n._multiplicities[static_cast<size_t>(mergedNodeId)] = multiplicity;
            }
            else if(typeOf(nodeId) == MultiElementType::Not)
                _n._multiplicities[static_cast<size_t>(nodeId)] = 1;
        }
        else
            _unusedNodeIds.emplace_back(nodeId);
    }

    _edgeIds.clear();
    _unusedEdgeIds.clear();
    std::ranges::fill(_e._multiplicities, 0);
    for(EdgeId edgeId(0); edgeId < nextEdgeId(); ++edgeId)
    {
        if(containsEdgeId(edgeId))
        {
            _edgeIds.emplace_back(edgeId);

            if(typeOf(edgeId) == MultiElementType::Head)
            {
                const auto& mergedEdgeIds = mergedEdgeIdsForEdgeId(edgeId);
                const auto multiplicity = mergedEdgeIds.size();
                for(const auto mergedEdgeId : mergedEdgeIds)
                    _e._multiplicities[static_cast<size_t>(mergedEdgeId)] = multiplicity;
            }
            else if(typeOf(edgeId) == MultiElementType::Not)
                _e._multiplicities[static_cast<size_t>(edgeId)] = 1;
        }
        else
            _unusedEdgeIds.emplace_back(edgeId);
    }
    // NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

    return true;
}

