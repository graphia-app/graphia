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

#include "cxparser.h"

#include "shared/utils/json.h"

#include "shared/graph/igraphmodel.h"
#include "shared/graph/elementid.h"
#include "shared/graph/imutablegraph.h"

#include <QObject>
#include <QString>

#include <algorithm>
#include <map>
#include <string>
#include <type_traits>

using namespace Qt::Literals::StringLiterals;

CxParser::CxParser(IUserNodeData* userNodeData, IUserEdgeData* userEdgeData) :
    _userNodeData(userNodeData), _userEdgeData(userEdgeData)
{
    // Add this up front, so that it appears first in the attribute table
    userNodeData->add(nodeNameAttribute());
}

static bool parseCx1(const json& jsonArray, IGraphModel* graphModel,
    IParser* parser, IUserNodeData* userNodeData, IUserEdgeData* userEdgeData)
{
    std::map<int, NodeId> cxIdToNodeId;
    std::map<int, EdgeId> cxIdToEdgeId;

    for(const auto& j : jsonArray)
    {
        if(j.contains("nodes"))
        {
            const auto& nodesArray = j["nodes"];
            const auto numNodes = static_cast<int>(nodesArray.size());
            int i = 0;
            for(const auto& node : nodesArray)
            {
                if(!node.contains("@id"))
                {
                    parser->setFailureReason(QObject::tr("Node is missing ID."));
                    return false;
                }

                const auto nodeId = graphModel->mutableGraph().addNode();

                if(!node["@id"].is_number())
                {
                    parser->setFailureReason(QObject::tr("Node ID is not a number."));
                    return false;
                }

                const auto cxId = node["@id"].get<int>();
                cxIdToNodeId[cxId] = nodeId;

                if(node.contains("n") && node["n"].is_string())
                {
                    const auto name = QString::fromStdString(node["n"].get<std::string>());
                    userNodeData->setValueBy(nodeId, IParser::nodeNameAttribute(), name);
                    graphModel->setNodeName(nodeId, name);
                }

                if(node.contains("r") && node["r"].is_string())
                {
                    const auto represents = QString::fromStdString(node["r"].get<std::string>());
                    userNodeData->setValueBy(nodeId, CxParser::nodeRepresentsAttribute(), represents);
                }

                parser->setProgress((i++ * 100) / numNodes);

                if(parser->cancelled())
                    return false;
            }
        }
    }

    parser->setProgress(-1);

    for(const auto& j : jsonArray)
    {
        if(j.contains("edges"))
        {
            const auto& edgesArray = j["edges"];
            const auto numEdges = static_cast<int>(edgesArray.size());
            int i = 0;
            for(const auto& edge : edgesArray)
            {
                if(!edge.contains("@id"))
                {
                    parser->setFailureReason(QObject::tr("Edge is missing ID."));
                    return false;
                }

                if(!edge.contains("s") || !edge.contains("t"))
                {
                    parser->setFailureReason(QObject::tr("Edge is missing source and/or target IDs."));
                    return false;
                }

                const auto sourceCxId = edge["s"].is_number() ? edge["s"].get<int>() : -1;
                const auto targetCxId = edge["t"].is_number() ? edge["t"].get<int>() : -1;

                if(!cxIdToNodeId.contains(sourceCxId) || !cxIdToNodeId.contains(targetCxId))
                {
                    parser->setFailureReason(QObject::tr("Edge source or target ID is unknown."));
                    return false;
                }

                const auto sourceId = cxIdToNodeId.at(sourceCxId);
                const auto targetId = cxIdToNodeId.at(targetCxId);

                const auto edgeId = graphModel->mutableGraph().addEdge(sourceId, targetId);

                if(!edge["@id"].is_number())
                {
                    parser->setFailureReason(QObject::tr("Edge ID is not a number."));
                    return false;
                }

                const auto cxId = edge["@id"].get<int>();
                cxIdToEdgeId[cxId] = edgeId;

                if(edge.contains("i") && edge["i"].is_string())
                {
                    const auto interaction = QString::fromStdString(edge["i"].get<std::string>());
                    userEdgeData->setValueBy(edgeId, CxParser::edgeInteractionAttribute(), interaction);
                }

                parser->setProgress((i++ * 100) / numEdges);

                if(parser->cancelled())
                    return false;
            }
        }
    }

    const auto addAttribute = [parser](const json& attribute, const auto& idMap, auto& userData)
    {
        if(!attribute.contains("po") || !attribute["po"].is_number())
        {
            parser->setFailureReason(QObject::tr("Attribute is missing ID."));
            return false;
        }

        if(!attribute.contains("n") || !attribute.contains("v"))
        {
            parser->setFailureReason(QObject::tr("Attribute is missing name or value."));
            return false;
        }

        if(!attribute["n"].is_string())
        {
            parser->setFailureReason(QObject::tr("Attribute name is not a string."));
            return false;
        }

        const auto attributeName = QString::fromStdString(attribute["n"].get<std::string>());

        if(!attribute["v"].is_string() && !attribute["v"].is_array())
        {
            parser->setFailureReason(QObject::tr("Attribute '%1' value is not a string or list.").arg(attributeName));
            return false;
        }

        const auto cxId = attribute["po"].get<int>();

        if(!idMap.contains(cxId))
        {
            parser->setFailureReason(QObject::tr("Attribute '%1' ID not in graph.").arg(attributeName));
            return false;
        }

        const auto elementId = idMap.at(cxId);
        const auto attributeValue = attribute["v"].is_string() ?
            QString::fromStdString(attribute["v"].get<std::string>()) :
            QString::fromStdString(attribute["v"].dump());

        userData.setValueBy(elementId, userData.undeclaredVectorName(attributeName), attributeValue);

        return true;
    };

    parser->setProgress(-1);

    for(const auto& j : jsonArray)
    {
        if(j.contains("nodeAttributes"))
        {
            const auto& nodeAttributesArray = j["nodeAttributes"];
            const auto numNodeAttributes = static_cast<int>(nodeAttributesArray.size());
            int i = 0;
            for(const auto& nodeAttribute : nodeAttributesArray)
            {
                if(!addAttribute(nodeAttribute, cxIdToNodeId, *userNodeData))
                    return false;

                parser->setProgress((i++ * 100) / numNodeAttributes);

                if(parser->cancelled())
                    return false;
            }
        }
        else if(j.contains("edgeAttributes"))
        {
            const auto& edgeAttributesArray = j["edgeAttributes"];
            const auto numEdgeAttributes = static_cast<int>(edgeAttributesArray.size());
            int i = 0;
            for(const auto& edgeAttribute : edgeAttributesArray)
            {
                if(!addAttribute(edgeAttribute, cxIdToEdgeId, *userEdgeData))
                    return false;

                parser->setProgress((i++ * 100) / numEdgeAttributes);

                if(parser->cancelled())
                    return false;
            }
        }
    }

    return true;
}

static bool parseCx2(const json& jsonArray, IGraphModel* graphModel,
    IParser* parser, IUserNodeData* userNodeData, IUserEdgeData* userEdgeData)
{
    std::map<std::string, std::string> nodeAttributeAliases;
    std::map<std::string, std::string> edgeAttributeAliases;

    const auto findAttributeAliases = [](const json& declaration, std::map<std::string, std::string>& map)
    {
        if(!declaration.is_object())
            return;

        for(const auto& attribute : declaration.items())
        {
            const auto& longName = attribute.key();
            const auto& members = attribute.value();
            if(members.contains("a"))
            {
                const auto& shortName = members["a"].get<std::string>();
                map[shortName] = longName;
            }
        }
    };

    parser->setProgress(-1);

    for(const auto& j : jsonArray)
    {
        if(j.contains("attributeDeclarations"))
        {
            const auto& attributeDeclarations = j["attributeDeclarations"];

            for(const auto& attributeDeclaration : attributeDeclarations)
            {
                if(attributeDeclaration.contains("nodes"))
                    findAttributeAliases(attributeDeclaration["nodes"], nodeAttributeAliases);

                if(attributeDeclaration.contains("edges"))
                    findAttributeAliases(attributeDeclaration["edges"], edgeAttributeAliases);
            }
        }
    }

    const auto addAttribute = [graphModel](auto elementId, const json& attributes,
        const auto& aliases, auto& userData)
    {
        for(const auto& attribute : attributes.items())
        {
            auto name = attribute.key();
            const auto& attributeValue = attribute.value().is_string() ?
                QString::fromStdString(attribute.value().get<std::string>()) :
                QString::fromStdString(attribute.value().dump());

            if constexpr(std::is_same_v<decltype(elementId), NodeId>)
            {
                if(name == "n")
                {
                    graphModel->setNodeName(elementId, attributeValue);
                    userData.setValueBy(elementId, IParser::nodeNameAttribute(), attributeValue);
                    continue;
                }
            }

            if(aliases.contains(name))
                name = aliases.at(name);

            const auto attributeName = userData.undeclaredVectorName(QString::fromStdString(name));
            userData.setValueBy(elementId, attributeName, attributeValue);
        }
    };

    std::map<int, NodeId> cxIdToNodeId;

    for(const auto& j : jsonArray)
    {
        if(j.contains("nodes"))
        {
            const auto& nodesArray = j["nodes"];
            const auto numNodes = static_cast<int>(nodesArray.size());
            int i = 0;
            for(const auto& node : nodesArray)
            {
                if(!node.contains("id"))
                {
                    parser->setFailureReason(QObject::tr("Node is missing ID."));
                    return false;
                }

                const auto nodeId = graphModel->mutableGraph().addNode();

                if(!node["id"].is_number())
                {
                    parser->setFailureReason(QObject::tr("Node ID is not a number."));
                    return false;
                }

                const auto cxId = node["id"].get<int>();
                cxIdToNodeId[cxId] = nodeId;

                if(node.contains("v") && node["v"].is_object())
                    addAttribute(nodeId, node["v"], nodeAttributeAliases, *userNodeData);

                parser->setProgress((i++ * 100) / numNodes);

                if(parser->cancelled())
                    return false;
            }
        }
    }

    parser->setProgress(-1);

    for(const auto& j : jsonArray)
    {
        if(j.contains("edges"))
        {
            const auto& edgesArray = j["edges"];
            const auto numEdges = static_cast<int>(edgesArray.size());
            int i = 0;
            for(const auto& edge : edgesArray)
            {
                if(!edge.contains("id"))
                {
                    parser->setFailureReason(QObject::tr("Edge is missing ID."));
                    return false;
                }

                if(!edge.contains("s") || !edge.contains("t"))
                {
                    parser->setFailureReason(QObject::tr("Edge is missing source and/or target IDs."));
                    return false;
                }

                const auto sourceCxId = edge["s"].is_number() ? edge["s"].get<int>() : -1;
                const auto targetCxId = edge["t"].is_number() ? edge["t"].get<int>() : -1;

                if(!cxIdToNodeId.contains(sourceCxId) || !cxIdToNodeId.contains(targetCxId))
                {
                    parser->setFailureReason(QObject::tr("Edge source or target ID is unknown."));
                    return false;
                }

                const auto sourceId = cxIdToNodeId.at(sourceCxId);
                const auto targetId = cxIdToNodeId.at(targetCxId);

                const auto edgeId = graphModel->mutableGraph().addEdge(sourceId, targetId);

                if(edge.contains("v") && edge["v"].is_object())
                    addAttribute(edgeId, edge["v"], edgeAttributeAliases, *userEdgeData);

                parser->setProgress((i++ * 100) / numEdges);

                if(parser->cancelled())
                    return false;
            }
        }
    }

    return true;
}

bool CxParser::parseJson(const json& jsonArray, IGraphModel* graphModel)
{
    if(jsonArray.is_null() || !jsonArray.is_array() || jsonArray.empty())
    {
        setFailureReason(QObject::tr("Body is empty, or not an array."));
        return false;
    }

    const auto arrayContainsNonObjects = std::ranges::any_of(jsonArray, [](const auto& j)
    {
        return !j.is_object();
    });

    if(arrayContainsNonObjects)
    {
        setFailureReason(QObject::tr("Body contains elements that aren't objects."));
        return false;
    }

    const bool version1 = jsonArray.at(0).contains("numberVerification");
    if(version1)
        return parseCx1(jsonArray, graphModel, this, _userNodeData, _userEdgeData);

    const bool version2 = jsonArray.at(0).contains("CXVersion") &&
        jsonArray.at(0).at("CXVersion").is_string() &&
        jsonArray.at(0).at("CXVersion").get<std::string>().starts_with('2');
    if(version2)
        return parseCx2(jsonArray, graphModel, this, _userNodeData, _userEdgeData);;

    setFailureReason(QObject::tr("Unknown version."));
    return false;
}
