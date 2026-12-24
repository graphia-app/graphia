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

#ifndef TRANSFORMEDGRAPH_H
#define TRANSFORMEDGRAPH_H

#include "graphtransform.h"
#include "transformcache.h"

#include "app/graph/graph.h"
#include "app/graph/mutablegraph.h"

#include "shared/graph/grapharray.h"
#include "shared/utils/passkey.h"

#include <QString>
#include <QStringList>

#include <atomic>
#include <cstddef>
#include <map>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

class GraphModel;
class ICommand;

class TransformedGraph : public Graph
{
    Q_OBJECT

public:
    explicit TransformedGraph(GraphModel& graphModel, const MutableGraph& source);

    void enableAutoRebuild() { _autoRebuild = true; rebuild(); }
    void cancelRebuild();
    void addTransform(std::unique_ptr<GraphTransform> t) { _transforms.emplace_back(std::move(t)); }
    void clearTransforms() { _transforms.clear(); }
    size_t numTransforms() const { return _transforms.size(); }

    const TransformCache& cache() const { return _cache; }
    void setCache(TransformCache&& cache) { _cache = std::move(cache); }

    bool onAttributeValuesChangedExternally(const QStringList& changedAttributeNames);

    const std::vector<NodeId>& nodeIds() const override { return _target.nodeIds(); }
    size_t numNodes() const override { return _target.numNodes(); }
    const INode& nodeById(NodeId nodeId) const override { return _target.nodeById(nodeId); }
    bool containsNodeId(NodeId nodeId) const override { return _target.containsNodeId(nodeId); }
    MultiElementType typeOf(NodeId nodeId) const override { return _target.typeOf(nodeId); }
    ConstNodeIdDistinctSet mergedNodeIdsForNodeId(NodeId nodeId) const override { return _target.mergedNodeIdsForNodeId(nodeId); }
    int multiplicityOf(NodeId nodeId) const override { return _target.multiplicityOf(nodeId); }

    const std::vector<EdgeId>& edgeIds() const override { return _target.edgeIds(); }
    size_t numEdges() const override { return _target.numEdges(); }
    const IEdge& edgeById(EdgeId edgeId) const override { return _target.edgeById(edgeId); }
    bool containsEdgeId(EdgeId edgeId) const override { return _target.containsEdgeId(edgeId); }
    MultiElementType typeOf(EdgeId edgeId) const override { return _target.typeOf(edgeId); }
    ConstEdgeIdDistinctSet mergedEdgeIdsForEdgeId(EdgeId edgeId) const override { return _target.mergedEdgeIdsForEdgeId(edgeId); }
    int multiplicityOf(EdgeId edgeId) const override { return _target.multiplicityOf(edgeId); }

    EdgeIdDistinctSets edgeIdsForNodeId(NodeId nodeId) const override { return _target.edgeIdsForNodeId(nodeId); }

    std::vector<EdgeId> edgeIdsBetween(NodeId nodeIdA, NodeId nodeIdB) const override { return _target.edgeIdsBetween(nodeIdA, nodeIdB); }
    EdgeId firstEdgeIdBetween(NodeId nodeIdA, NodeId nodeIdB) const override { return _target.firstEdgeIdBetween(nodeIdA, nodeIdB); }
    bool edgeExistsBetween(NodeId nodeIdA, NodeId nodeIdB) const override { return _target.edgeExistsBetween(nodeIdA, nodeIdB); }
    bool nodeHasLoop(NodeId nodeId) const override { return _target.nodeHasLoop(nodeId); }

    MutableGraph& mutableGraph() { return _target; }
    const MutableGraph& mutableGraph() const { return _target; }

    void reserve(const Graph& other) override;
    TransformedGraph& operator=(const MutableGraph& other);

    bool update() override;

    // The obscure looking parameters here ensure that only GraphTransform can call these functions
    void resetChangeOccurred(const PassKey<GraphTransform>&) { _graphChangeOccurred = false; }
    bool changeOccurred(const PassKey<GraphTransform>&) const { return _graphChangeOccurred; }

    std::map<QString, QString> assignedAttributeNamesAtTransformIndex(int index) const;

private:
    GraphModel* _graphModel = nullptr;

    const MutableGraph* _source;
    std::vector<std::unique_ptr<GraphTransform>> _transforms;

    // TransformedGraph has the target as a member rather than inheriting
    // from MutableGraph for two reasons:
    //   1. A TransformedGraph shouldn't be mutable
    //   2. The signals the target emits must be intercepted before being
    //      passed on to other parts of the application
    MutableGraph _target;

    TransformCache _cache;

    using AssignedAttributeNamesMap = std::map<int, std::map<QString, QString>>;
    AssignedAttributeNamesMap _assignedAttributeNames;

    bool _graphChangeOccurred = false;
    bool _changeSignalsEmitted = false;
    bool _autoRebuild = false;

    std::atomic_bool _cancelled;
    bool _rebuilding = false;

    std::mutex _currentTransformMutex;
    GraphTransform* _currentTransform = nullptr;

    class State
    {
    private:
        enum class Value : unsigned char { Removed, Unchanged, Added };
        Value state = Value::Unchanged;

    public:
        void add()     { state = state == Value::Removed ? Value::Unchanged : Value::Added; }
        void remove()  { state = state == Value::Added ?   Value::Unchanged : Value::Removed; }

        bool added() const   { return state == Value::Added; }
        bool removed() const { return state == Value::Removed; }
    };

    NodeArray<State> _nodesState;
    EdgeArray<State> _edgesState;
    NodeArray<State> _previousNodesState;
    EdgeArray<State> _previousEdgesState;

    void rebuild();

    void setCurrentTransform(GraphTransform* currentTransform);

private slots:
    void onTargetGraphChanged(const Graph* graph);

signals:
    void attributeValuesChanged(QStringList attributeNames);
};

#endif // TRANSFORMEDGRAPH_H
