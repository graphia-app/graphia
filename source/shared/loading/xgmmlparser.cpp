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

#include "xgmmlparser.h"

#include "shared/graph/igraphmodel.h"
#include "shared/graph/imutablegraph.h"
#include "shared/utils/container.h"
#include "shared/utils/json.h"

#include <QXmlStreamReader>
#include <QFile>
#include <QDebug>
#include <QUrl>

#include <stack>
#include <map>
#include <utility>
#include <vector>

using namespace Qt::Literals::StringLiterals;

XgmmlParser::XgmmlParser(IUserNodeData* userNodeData, IUserEdgeData* userEdgeData) :
    _userNodeData(userNodeData), _userEdgeData(userEdgeData)
{
    // Add this up front, so that it appears first in the attribute table
    userNodeData->add(nodeNameAttribute());

    userEdgeData->declare(edgeNameAttribute());
    userEdgeData->declare(edgeLabelAttribute());
    userEdgeData->declare(edgeWeightAttribute());
}

bool XgmmlParser::parse(const QUrl& url, IGraphModel* graphModel)
{
    Q_ASSERT(graphModel != nullptr);
    if(graphModel == nullptr)
        return false;

    QFile file(url.toLocalFile());
    if(!file.open(QFile::ReadOnly))
    {
        setFailureReason(QObject::tr("Unable to Open File."));
        return false;
    }

    auto fileSize = file.size();
    if(fileSize == 0)
    {
        setFailureReason(QObject::tr("File is empty."));
        return false;
    }

    setProgress(-1);

    QXmlStreamReader xsr(&file);
    std::stack<QString> stack;
    std::map<QString, NodeId> nodes;

    bool xgmmlElementFound = false;
    int graphNestLevel = 0;
    NodeId activeNodeId;
    EdgeId activeEdgeId;

    // An att within an att is an element of a list
    int attNestLevel = 0;
    QString activeAttributeName;
    json listValues = json::array();

    // Edges may be declared before their nodes, in which case they're created at the end
    struct PendingEdge
    {
        QString _source;
        QString _target;
        std::vector<std::pair<QString, QString>> _values;
    };

    std::vector<PendingEdge> pendingEdges;
    bool pendingEdgeActive = false;

    auto setEdgeValue = [&](const QString& vectorName, const QString& value)
    {
        if(!activeEdgeId.isNull())
            _userEdgeData->setValueBy(activeEdgeId, vectorName, value);
        else if(pendingEdgeActive)
            pendingEdges.back()._values.emplace_back(vectorName, value);
    };

    auto setAttributeValue = [&](const QString& value)
    {
        if(activeAttributeName.isEmpty())
            return;

        if(!activeNodeId.isNull())
        {
            _userNodeData->setValueBy(activeNodeId,
                _userNodeData->undeclaredVectorName(activeAttributeName), value);
        }
        else
            setEdgeValue(_userEdgeData->undeclaredVectorName(activeAttributeName), value);
    };

    auto processToken = [&](QXmlStreamReader::TokenType tokenType)
    {
        if(!activeNodeId.isNull() && !activeEdgeId.isNull())
        {
            setFailureReason(QObject::tr("Node and edge both active: %1 %2")
                .arg(static_cast<int>(activeNodeId)).arg(static_cast<int>(activeEdgeId)));
            return false;
        }

        switch(tokenType)
        {
        case QXmlStreamReader::StartElement:
        {
            const auto& elementName = xsr.name();
            stack.push(elementName.toString());
            const auto& attributes = xsr.attributes();

            if(elementName == u"graph"_s)
            {
                if(graphNestLevel == 0)
                    xgmmlElementFound = true;
                graphNestLevel++;

                if(graphNestLevel > 1)
                {
                    qDebug() << "WARNING: nested graphs not supported";
                }
            }

            if(graphNestLevel != 1)
                break;

            if(elementName == u"node"_s)
            {
                if(!attributes.hasAttribute(u"id"_s))
                {
                    setFailureReason(QObject::tr("Node has no id."));
                    return false;
                }

                const auto& id = attributes.value(u"id"_s).toString();

                if(u::contains(nodes, id))
                {
                    setFailureReason(QObject::tr("Duplicate node id: %1").arg(id));
                    return false;
                }

                activeNodeId = graphModel->mutableGraph().addNode();
                nodes.emplace(id, activeNodeId);

                auto nodeName = attributes.value(u"label"_s).toString();
                if(nodeName.isEmpty())
                    nodeName = id;

                _userNodeData->setValueBy(activeNodeId, nodeNameAttribute(), nodeName);
                graphModel->setNodeName(activeNodeId, nodeName);
            }
            else if(elementName == u"edge"_s)
            {
                if(!attributes.hasAttribute(u"source"_s))
                {
                    setFailureReason(QObject::tr("Edge missing source."));
                    return false;
                }

                if(!attributes.hasAttribute(u"target"_s))
                {
                    setFailureReason(QObject::tr("Edge missing target."));
                    return false;
                }

                const auto& sourceName = attributes.value(u"source"_s).toString();
                const auto& targetName = attributes.value(u"target"_s).toString();

                if(u::contains(nodes, sourceName) && u::contains(nodes, targetName))
                    activeEdgeId = graphModel->mutableGraph().addEdge(nodes.at(sourceName), nodes.at(targetName));
                else
                {
                    pendingEdges.push_back({._source = sourceName, ._target = targetName, ._values = {}});
                    pendingEdgeActive = true;
                }

                if(attributes.hasAttribute(u"id"_s))
                    setEdgeValue(edgeNameAttribute()._name, attributes.value(u"id"_s).toString());

                if(attributes.hasAttribute(u"label"_s))
                    setEdgeValue(edgeLabelAttribute()._name, attributes.value(u"label"_s).toString());

                if(attributes.hasAttribute(u"weight"_s))
                    setEdgeValue(edgeWeightAttribute()._name, attributes.value(u"weight"_s).toString());
            }
            else if(elementName == u"att"_s)
            {
                attNestLevel++;

                if(attNestLevel == 1)
                {
                    activeAttributeName = attributes.value(u"name"_s).toString();

                    if(attributes.hasAttribute(u"value"_s))
                        setAttributeValue(attributes.value(u"value"_s).toString());
                }
                else if(attNestLevel == 2 && attributes.hasAttribute(u"value"_s))
                    listValues.push_back(attributes.value(u"value"_s).toString().toStdString());
            }

            break;
        }

        case QXmlStreamReader::EndElement:
        {
            const auto& elementName = xsr.name();

            if(stack.empty())
            {
                setFailureReason(QObject::tr("Orphan end element: %1").arg(elementName));
                return false;
            }

            const auto& top = stack.top();
            if(top != xsr.name())
            {
                setFailureReason(QObject::tr("Start and end element mismatch: %1 != %2")
                    .arg(top, elementName));
                return false;
            }

            stack.pop();

            if(elementName == u"graph"_s)
                graphNestLevel--;

            if(graphNestLevel != 1)
                break;

            if(elementName == u"node"_s)
                activeNodeId.setToNull();
            else if(elementName == u"edge"_s)
            {
                activeEdgeId.setToNull();
                pendingEdgeActive = false;
            }
            else if(elementName == u"att"_s)
            {
                if(attNestLevel == 1 && !listValues.empty())
                {
                    setAttributeValue(QString::fromStdString(listValues.dump()));
                    listValues.clear();
                }

                attNestLevel--;
            }

            break;
        }

        default:
            break;
        }

        return true;
    };

    bool success = true;
    while(!xsr.atEnd() && success)
    {
        auto percent = static_cast<int>((file.pos() * 100) / fileSize);
        setProgress(percent);
        success = processToken(xsr.readNext());

        if(cancelled())
            return false;
    }

    setProgress(-1);

    if(!success)
        return false;

    if(!xgmmlElementFound)
    {
        setFailureReason(QObject::tr("graph header not found."));
        return false;
    }

    if(xsr.hasError())
    {
        setFailureReason(QObject::tr("XML parse error: %1").arg(xsr.errorString()));
        return false;
    }

    for(const auto& pendingEdge : pendingEdges)
    {
        if(!u::contains(nodes, pendingEdge._source) || !u::contains(nodes, pendingEdge._target))
        {
            qDebug() << "WARNING: Edge has unknown source or target:" << pendingEdge._source << pendingEdge._target;
            continue;
        }

        auto edgeId = graphModel->mutableGraph().addEdge(nodes.at(pendingEdge._source), nodes.at(pendingEdge._target));

        for(const auto& [vectorName, value] : pendingEdge._values)
            _userEdgeData->setValueBy(edgeId, vectorName, value);
    }

    return true;
}
