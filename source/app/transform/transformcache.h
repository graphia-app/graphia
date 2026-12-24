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

#ifndef TRANSFORMCACHE_H
#define TRANSFORMCACHE_H

#include "graphtransformconfig.h"
#include "app/graph/mutablegraph.h"
#include "app/attributes/attribute.h"

#include <QString>

#include <algorithm>
#include <map>
#include <memory>
#include <utility>
#include <vector>

class TransformedGraph;
class GraphModel;
class IGraph;

class TransformCache
{
public:
    struct Result
    {
        Result() = default;

        Result(const Result& other) :
            _index(other._index),
            _config(other._config),
            _graph(other._graph ? std::make_unique<MutableGraph>(*other._graph) : nullptr),
            _addedOrChangedAttributes(other._addedOrChangedAttributes),
            _assignedAttributeNames(other._assignedAttributeNames),
            _precursorHash(other._precursorHash)
        {}

        Result(Result&& other) noexcept :
            _index(other._index),
            _config(std::move(other._config)),
            _graph(std::move(other._graph)),
            _addedOrChangedAttributes(std::move(other._addedOrChangedAttributes)),
            _assignedAttributeNames(std::move(other._assignedAttributeNames)),
            _precursorHash(std::move(other._precursorHash))
        {}

        Result& operator=(Result&& other) noexcept
        {
            _index = other._index;
            _config = std::move(other._config);
            _graph = std::move(other._graph);
            _addedOrChangedAttributes = std::move(other._addedOrChangedAttributes);
            _assignedAttributeNames = std::move(other._assignedAttributeNames);
            _precursorHash = std::move(other._precursorHash);

            return *this;
        }

        bool changesGraph() const { return _graph != nullptr; }
        bool wasApplied() const { return changesGraph() || !_addedOrChangedAttributes.empty(); }

        std::vector<QString> referencedAttributeNames() const
        {
            return _config.referencedAttributeNames();
        }

        QString requestedAttributeName(const QString& assignedName) const
        {
            const auto it = std::ranges::find_if(_assignedAttributeNames,
                [&assignedName](const auto& names) { return names.second == assignedName; });

            return it != _assignedAttributeNames.end() ? it->first : QString{};
        }

        int _index = -1;
        GraphTransformConfig _config;
        std::unique_ptr<MutableGraph> _graph;
        std::map<QString, Attribute> _addedOrChangedAttributes;
        std::map<QString, QString> _assignedAttributeNames;
        QString _precursorHash;
    };

    using ResultSet = std::vector<Result>;

private:
    bool lastResultChangesGraph() const;
    bool lastResultChangedAnyOf(const std::vector<QString>& attributeNames) const;
    std::vector<QString> attributesChangedByLastResult() const;

    GraphModel* _graphModel;
    std::vector<ResultSet> _cache;
    std::vector<Result> _loadedResults;

public:
    explicit TransformCache(GraphModel& graphModel);
    TransformCache(const TransformCache& other) = default;
    TransformCache(TransformCache&& other) noexcept = default;
    TransformCache& operator=(TransformCache&& other) noexcept;

    bool empty() const { return _cache.empty(); }
    void clear() { _cache.clear(); }
    void add(Result&& result);
    void addLoaded(Result&& result) { _loadedResults.emplace_back(std::move(result)); }
    void attributeAddedOrChanged(const QString& attributeName);
    Result apply(int index, const GraphTransformConfig& config, TransformedGraph& graph);

    const std::vector<ResultSet>& resultSets() const { return _cache; }
    const MutableGraph* graph() const;
    std::map<QString, Attribute> attributes() const;

    QString precursorHash(const GraphTransformConfig& config, const IGraph& graph) const;
};

#endif // TRANSFORMCACHE_H
