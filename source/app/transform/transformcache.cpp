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

#include "transformcache.h"

#include "app/graph/graphmodel.h"
#include "app/transform/transformedgraph.h"

#include "shared/attributes/iattribute.h"
#include "shared/graph/igraph.h"

#include "shared/utils/iterator_range.h"
#include "shared/utils/container.h"

#include <QByteArray>
#include <QCryptographicHash>
#include <QDataStream>
#include <QIODevice>

#include <algorithm>
#include <iterator>

TransformCache::TransformCache(GraphModel& graphModel) :
    _graphModel(&graphModel)
{}

TransformCache& TransformCache::operator=(TransformCache&& other) noexcept
{
    _graphModel = other._graphModel;
    _cache = std::move(other._cache);
    _loadedResults = std::move(other._loadedResults);
    return *this;
}

bool TransformCache::lastResultChangesGraph() const
{
    return std::any_of(_cache.back().begin(), _cache.back().end(), [](const auto& result)
    {
        return result._graph != nullptr;
    });
}

bool TransformCache::lastResultChangedAnyOf(const std::vector<QString>& attributeNames) const
{
    return !u::setIntersection(attributesChangedByLastResult(), attributeNames).empty();
}

std::vector<QString> TransformCache::attributesChangedByLastResult() const
{
    std::vector<QString> attributeNames;

    for(const auto& result : _cache.back())
    {
        auto addedOrChangedAttributeNames = u::keysFor(result._addedOrChangedAttributes);

        attributeNames.insert(attributeNames.end(),
            addedOrChangedAttributeNames.begin(),
            addedOrChangedAttributeNames.end());
    }

    return attributeNames;
}

void TransformCache::add(TransformCache::Result&& result)
{
    if(_cache.empty() || lastResultChangesGraph() || lastResultChangedAnyOf(result.referencedAttributeNames()))
        _cache.emplace_back();

    _cache.back().emplace_back(std::move(result));
}

void TransformCache::attributeAddedOrChanged(const QString& attributeName)
{
    // When an attribute is added its values may differ to previous incarnations, so
    // invalidate any subsequent entries that depend on it
    // Furthermore, if any entries are /creating/ the same attribute that we're adding,
    // invalidate those too as their names will need to be regenerated
    const auto invalidatedBy = [&attributeName](const Result& result)
    {
        return std::ranges::contains(result._config.referencedAttributeNames(), attributeName) ||
            result._addedOrChangedAttributes.contains(attributeName);
    };

    for(auto resultSetIt = _cache.begin(); resultSetIt != _cache.end(); ++resultSetIt)
    {
        auto& resultSet = *resultSetIt;
        const auto resultIt = std::ranges::find_if(resultSet, invalidatedBy);

        if(resultIt == resultSet.end())
            continue;

        // The results before it in its set don't depend on it, so remain valid
        resultSet.erase(resultIt, resultSet.end());

        // All subsequent result sets are now also invalid, as is this one if it's empty
        _cache.erase(resultSet.empty() ? resultSetIt : std::next(resultSetIt), _cache.end());
        break;
    }
}

TransformCache::Result TransformCache::apply(int index, const GraphTransformConfig& config, TransformedGraph& graph)
{
    TransformCache::Result result;
    result._config = config;

    const bool useLoaded = _cache.empty();
    auto& resultSet = useLoaded ? _loadedResults : _cache.front();

    const auto it = std::ranges::find_if(resultSet,
    [this, index, &config](const auto& cachedResult)
    {
        return cachedResult._index == index && cachedResult._config.equals(config) &&
            std::ranges::all_of(config.referencedAttributeNames(), [this](const auto& attributeName)
            { return _graphModel->attributeExists(attributeName); });
    });

    if(it != resultSet.end() && (!useLoaded || it->_precursorHash == precursorHash(config, graph)))
    {
        auto& cachedResult = *it;

        // Apply the cached result
        _graphModel->addAttributes(cachedResult._addedOrChangedAttributes);
        if(cachedResult._graph != nullptr)
        {
            graph = *cachedResult._graph;
            graph.update();
        }

        result = std::move(cachedResult);

        if(result._graph != nullptr)
        {
            // If the graph was changed, remove the entire set...
            _cache.erase(_cache.begin());
        }
        else
        {
            // ...otherwise just remove the specific result
            resultSet.erase(it);

            // If that was the last result, remove the set as well
            if(!useLoaded && resultSet.empty())
                _cache.erase(_cache.begin());
        }
    }

    return result;
}

const MutableGraph* TransformCache::graph() const
{
    // Return the last graph in the cache
    for(const auto& resultSet : make_iterator_range(_cache.rbegin(), _cache.rend()))
    {
        const auto& cachedResults = make_iterator_range(resultSet.rbegin(), resultSet.rend());
        const auto it = std::ranges::find_if(cachedResults,
        [](const auto& cachedResult)
        {
            return cachedResult._graph != nullptr;
        });

        if(it != cachedResults.end())
            return it->_graph.get();
    }

    return nullptr;
}

std::map<QString, Attribute> TransformCache::attributes() const
{
    std::map<QString, Attribute> map;

    for(const auto& resultSet : _cache)
    {
        for(const auto& cachedResult : resultSet)
        {
            for(const auto& [attributeName, attribute] : cachedResult._addedOrChangedAttributes)
                map[attributeName] = attribute;
        }
    }

    return map;
}

QString TransformCache::precursorHash(const GraphTransformConfig& config, const IGraph& graph) const
{
    QByteArray input;
    QDataStream stream(&input, QIODevice::WriteOnly);

    stream << static_cast<int>(graph.numNodes()) << static_cast<int>(graph.numEdges());

    for(const auto nodeId : graph.nodeIds())
        stream << static_cast<int>(nodeId);

    for(const auto edgeId : graph.edgeIds())
    {
        const auto& edge = graph.edgeById(edgeId);
        stream << static_cast<int>(edgeId) << static_cast<int>(edge.sourceId()) << static_cast<int>(edge.targetId());
    }

    for(const auto& attributeName : config.referencedAttributeNames())
    {
        const auto attribute = _graphModel->attributeValueByName(attributeName);

        if(!attribute.isValid() || attribute.hasParameter())
            return {};

        const auto addValues = [&](const auto& elementIds)
        {
            for(const auto elementId : elementIds)
            {
                stream << attribute.valueMissingOf(elementId);

                switch(attribute.valueType())
                {
                case ValueType::Int:    stream << attribute.intValueOf(elementId); break;
                case ValueType::String: stream << attribute.stringValueOf(elementId); break;
                default:                stream << attribute.numericValueOf(elementId); break;
                }
            }
        };

        switch(attribute.elementType())
        {
        case ElementType::Node: addValues(graph.nodeIds()); break;
        case ElementType::Edge: addValues(graph.edgeIds()); break;
        default: return {};
        }
    }

    return QString::fromLatin1(QCryptographicHash::hash(input, QCryptographicHash::Sha1).toHex());
}
