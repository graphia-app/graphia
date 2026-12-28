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

#include "gmlsaver.h"

#include "shared/attributes/iattribute.h"
#include "shared/graph/igraph.h"
#include "shared/graph/igraphmodel.h"

#include <QLocale>
#include <QObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextStream>

#include <cmath>
#include <cstddef>
#include <map>
#include <set>
#include <vector>

using namespace Qt::Literals::StringLiterals;

bool GMLSaver::save()
{
    QSaveFile file(_url.toLocalFile());
    file.setDirectWriteFallback(true);
    if(!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;

    int level = 0;

    const size_t numElements = _graphModel->attributeNames().size() +
        _graphModel->graph().numNodes() +
        _graphModel->graph().numEdges();
    size_t runningCount = 0;

    auto escape = [](const QString& string)
    {
        return string.toHtmlEscaped();
    };

    const auto exportedNames = exportedAttributeNames(*_graphModel);

    std::map<QString, QString> alphanumAttributeNames;

    // The keys the file already uses for nodes and edges, which attributes mustn't be written as
    std::set<QString> usedCleanNames{u"id"_s, u"label"_s, u"source"_s, u"target"_s};

    setPhase(QObject::tr("Attributes"));
    for(const auto& attributeName : _graphModel->attributeNames())
    {
        if(!exportedNames.contains(attributeName))
            continue;

        auto cleanName = exportedNames.at(attributeName);
        static const QRegularExpression re(uR"([^a-zA-Z\d])"_s);
        cleanName.remove(re);
        if(cleanName.isEmpty())
            cleanName = u"Attribute"_s;

        if(cleanName.at(0).isDigit())
            cleanName = u"Attribute"_s + cleanName;

        // Duplicate attributenames can occur when removing non alphanum chars, append a number.
        if(usedCleanNames.contains(cleanName))
        {
            int suffix = 1;
            while(true)
            {
                auto uniqueCleanName = cleanName;
                uniqueCleanName.append(QString::number(suffix++));
                if(!usedCleanNames.contains(uniqueCleanName))
                {
                    cleanName = uniqueCleanName;
                    break;
                }
            }
        }

        usedCleanNames.insert(cleanName);
        alphanumAttributeNames[attributeName] = cleanName;

        runningCount++;
        setProgress(static_cast<int>(runningCount * 100 / numElements));
    }

    QTextStream stream(&file);
    stream << "graph\n[\n";
    level++;

    const auto attributes = [&](auto elementId, const std::vector<QString>& attributeNames)
    {
        for(const auto& attributeName : attributeNames)
        {
            const auto* attribute = _graphModel->attributeByName(attributeName);
            if(attribute->hasParameter() || !exportedNames.contains(attributeName))
                continue;

            if((attribute->valueType() & ValueType::Numerical) && attribute->valueMissingOf(elementId))
                continue;

            if(attribute->valueType() == ValueType::String)
            {
                const QString escapedValue = escape(attribute->displayValue(attribute->stringValueOf(elementId)));
                stream << indent(level) << alphanumAttributeNames[attributeName] << " "
                       << u"\"%1\""_s.arg(escapedValue) << "\n";
            }
            else if(attribute->valueType() == ValueType::Int)
            {
                stream << indent(level) << alphanumAttributeNames[attributeName] << " "
                       << attribute->intValueOf(elementId) << "\n";
            }
            else if(attribute->valueType() & ValueType::Numerical)
            {
                const auto value = attribute->numericValueOf(elementId);
                if(!std::isnan(value))
                {
                    stream << indent(level) << alphanumAttributeNames[attributeName] << " "
                           << QString::number(value, 'g', QLocale::FloatingPointShortest) << "\n";
                }
            }
        }
    };

    setPhase(QObject::tr("Nodes"));
    for(const auto nodeId : _graphModel->graph().nodeIds())
    {
        const QString nodeName = escape(_graphModel->nodeName(nodeId));
        stream << indent(level) << "node\n";
        stream << indent(level) << "[\n";
        level++;
        stream << indent(level) << "id " << static_cast<int>(nodeId) << "\n";
        const QString labelString = u"\"%1\""_s.arg(nodeName);
        stream << indent(level) << "label " << labelString << "\n";
        attributes(nodeId, _graphModel->attributeNames(ElementType::Node));
        stream << indent(--level) << "]\n"; // node

        runningCount++;
        setProgress(static_cast<int>(runningCount * 100 / numElements));
    }

    setPhase(QObject::tr("Edges"));
    for(const auto edgeId : _graphModel->graph().edgeIds())
    {
        const auto& edge = _graphModel->graph().edgeById(edgeId);

        stream << indent(level) << "edge\n";
        stream << indent(level) << "[\n";
        level++;
        stream << indent(level) << "source " << static_cast<int>(edge.sourceId()) << "\n";
        stream << indent(level) << "target " << static_cast<int>(edge.targetId()) << "\n";
        attributes(edgeId, _graphModel->attributeNames(ElementType::Edge));
        stream << indent(--level) << "]\n"; // edge

        runningCount++;
        setProgress(static_cast<int>(runningCount * 100 / numElements));
    }

    stream << indent(--level) << "]\n"; // graph
    stream.flush();

    return stream.status() == QTextStream::Ok && file.commit();
}
