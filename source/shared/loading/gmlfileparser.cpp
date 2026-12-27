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

#include "gmlfileparser.h"

#include "shared/attributes/valuetype.h"

#include "shared/graph/elementid.h"
#include "shared/graph/igraphmodel.h"
#include "shared/graph/imutablegraph.h"

#include "shared/utils/recursivevalue.h"

#include <lexy_utils.h>
#include <lexy/action/parse.hpp>

#include <QByteArray>
#include <QFile>
#include <QObject>
#include <QRegularExpression>
#include <QLocale>
#include <QString>
#include <QtGlobal>
#include <QFileInfo>
#include <QTextDocumentFragment>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <variant>
#include <map>
#include <vector>

using namespace Qt::Literals::StringLiterals;

// https://www.google.com/search?q=gml-technical-report.pdf

namespace LexyGmlParser
{
namespace
{
struct KeyValue;
using List = std::vector<RecursiveValue<KeyValue>>;

using Value = std::variant<double, IntType, QString, List>;
struct KeyValue
{
    QString _key;
    Value _value;
};

namespace grammar
{
namespace dsl = lexy::dsl;

using lexyutils::anyByte;
using lexyutils::asQString;

struct Key
{
    static constexpr auto rule = dsl::identifier(dsl::ascii::alpha, dsl::ascii::alpha_digit);
    static constexpr auto value = asQString;
};

// Note there is no escaping mechanism; the string simply ends at the next quote
struct QuotedString : lexy::token_production
{
    static constexpr auto rule = dsl::lit_c<'"'> >>
        (dsl::capture(dsl::token(dsl::while_(anyByte - dsl::lit_c<'"'>))) + dsl::lit_c<'"'>);

    static constexpr auto value = asQString;
};

struct Number
{
    static constexpr auto rule = dsl::capture(lexyutils::number);
    static constexpr auto value = lexyutils::asNumber<LexyGmlParser::Value>;
};

struct List;

struct Value
{
    static constexpr auto rule = dsl::p<Number> | dsl::p<QuotedString> |
        (dsl::lit_c<'['> >> (dsl::recurse<List> + dsl::lit_c<']'>));

    static constexpr auto value = lexy::construct<LexyGmlParser::Value>;
};

struct KeyValue
{
    static constexpr auto rule = dsl::p<Key> >> dsl::p<Value>;
    static constexpr auto value = lexy::construct<LexyGmlParser::KeyValue>;
};

struct List
{
    static constexpr auto rule = dsl::opt(dsl::list(dsl::p<KeyValue>));
    static constexpr auto value = lexy::as_list<LexyGmlParser::List>;
};

struct Gml
{
    // Lines beginning with # are comments
    static constexpr auto whitespace = dsl::ascii::space |
        (dsl::lit_c<'#'> >> dsl::until(dsl::ascii::newline).or_eof());

    static constexpr auto rule = dsl::p<List> + dsl::eof;
    static constexpr auto value = lexy::forward<LexyGmlParser::List>;
};
} // namespace grammar

struct Attribute
{
    Attribute(const QString& name, const QString& value) :
        _name(name), _value(value)
    {}

    QString _name;
    QString _value;
};
} // namespace

using AttributeVector = std::vector<Attribute>;

// Strings may contain HTML style character entities, e.g. &amp;, &#233; or &eacute;
static QString decodeEntities(const QString& string)
{
    if(!string.contains(u'&'))
        return string;

    static const QRegularExpression entityRe(uR"(&(#[0-9]+|#[xX][0-9a-fA-F]+|[a-zA-Z][a-zA-Z0-9]*);)"_s);

    QString decoded;
    qsizetype position = 0;

    for(auto it = entityRe.globalMatch(string); it.hasNext();)
    {
        const auto match = it.next();
        decoded += string.mid(position, match.capturedStart() - position);
        decoded += QTextDocumentFragment::fromHtml(match.captured()).toPlainText();
        position = match.capturedEnd();
    }

    decoded += string.mid(position);

    return decoded;
}

static AttributeVector processAttribute(const KeyValue& attribute)
{
    struct Visitor
    {
        QString _name;
        explicit Visitor(const QString& name) : _name(name) {}

        AttributeVector operator()(double v) const          { return {{_name, QString::number(v, 'g', QLocale::FloatingPointShortest)}}; }
        AttributeVector operator()(IntType v) const         { return {{_name, QString::number(v)}}; }
        AttributeVector operator()(const QString& v) const
        {
            return {{_name, decodeEntities(v)}};
        }
        AttributeVector operator()(const List& v) const
        {
            AttributeVector result;

            for(const auto& attribute : v)
            {
                const auto childAttributes = processAttribute(attribute.get());

                for(const auto& childAttribute : childAttributes)
                {
                    const QString subName = _name + u"."_s + childAttribute._name;
                    result.emplace_back(subName, childAttribute._value);
                }
            }

            return result;
        }
    };

    return std::visit(Visitor(attribute._key), attribute._value);
}

static bool build(GmlFileParser& parser, const List& gml, IGraphModel& graphModel,
    IUserNodeData& userNodeData, IUserEdgeData& userEdgeData)
{
    auto findIntValue = [](const List& list, const QString& key) -> const IntType*
    {
        const auto keyValue = std::ranges::find_if(list, [&key](auto& item)
        {
           return item.get()._key == key;
        });

        if(keyValue != list.end())
            return std::get_if<IntType>(&keyValue->get()._value);

        return nullptr;
    };

    std::map<IntType, NodeId> gmlIdToNodeId;

    const auto processNode = [&](const List& node)
    {
        const auto* id = findIntValue(node, u"id"_s);
        if(id == nullptr)
        {
            parser.setFailureReason(QObject::tr("A node has no integer id."));
            return false;
        }

        if(gmlIdToNodeId.contains(*id))
        {
            parser.setFailureReason(QObject::tr("More than one node has the id %1.").arg(*id));
            return false;
        }

        const auto nodeId = graphModel.mutableGraph().addNode();
        gmlIdToNodeId[*id] = nodeId;

        auto nodeName = QString::number(*id);

        for(const auto& attributeWrapper : node)
        {
            const auto& keyValue = attributeWrapper.get();
            if(keyValue._key == u"id"_s)
                continue;

            if(keyValue._key == u"label"_s && !std::holds_alternative<List>(keyValue._value))
            {
                // If there is a label attribute, use it as the node name, even if it's a number
                nodeName = processAttribute(keyValue).front()._value;
            }
            else
            {
                const auto attributes = processAttribute(keyValue);

                for(const auto& attribute : attributes)
                {
                    const QString attributeName = userNodeData.undeclaredVectorName(attribute._name);
                    userNodeData.setValueBy(nodeId, attributeName, attribute._value);
                }
            }
        }

        userNodeData.setValueBy(nodeId, IParser::nodeNameAttribute(), nodeName);
        graphModel.setNodeName(nodeId, nodeName);

        return true;
    };

    const auto processEdge = [&](const List& edge)
    {
        const auto* sourceId = findIntValue(edge, u"source"_s);
        const auto* targetId = findIntValue(edge, u"target"_s);

        if(sourceId == nullptr || targetId == nullptr)
        {
            parser.setFailureReason(QObject::tr("An edge has no integer source or target."));
            return false;
        }

        if(!gmlIdToNodeId.contains(*sourceId) || !gmlIdToNodeId.contains(*targetId))
        {
            parser.setFailureReason(QObject::tr("An edge from %1 to %2 refers to a node that doesn't exist.")
                .arg(*sourceId).arg(*targetId));
            return false;
        }

        const auto sourceNodeId = gmlIdToNodeId[*sourceId];
        const auto targetNodeId = gmlIdToNodeId[*targetId];
        const auto edgeId = graphModel.mutableGraph().addEdge(sourceNodeId, targetNodeId);

        for(const auto& attributeWrapper : edge)
        {
            const auto& keyValue = attributeWrapper.get();
            if(keyValue._key == u"source"_s || keyValue._key == u"target"_s)
                continue;

            const auto attributes = processAttribute(keyValue);

            for(const auto& attribute : attributes)
            {
                const QString attributeName = userEdgeData.undeclaredVectorName(attribute._name);
                userEdgeData.setValueBy(edgeId, attributeName, attribute._value);
            }
        }

        return true;
    };

    std::vector<const List*> edges;

    for(const auto& keyValue : gml)
    {
        const auto& key = keyValue.get()._key;
        uint64_t i = 0;

        if(key == u"graph"_s)
        {
            const auto* graph = std::get_if<List>(&keyValue.get()._value);

            if(graph == nullptr)
            {
                parser.setFailureReason(QObject::tr("graph is not a list."));
                return false;
            }

            for(const auto& element : *graph)
            {
                parser.setProgress(static_cast<int>((i++ * 100) / graph->size()));

                const auto& type = element.get()._key;
                const auto* value = std::get_if<List>(&element.get()._value);

                if(value == nullptr)
                    continue;

                bool success = true;

                if(type == u"node"_s)
                    success = processNode(*value);
                else if(type == u"edge"_s)
                    edges.push_back(value);

                if(!success || parser.cancelled())
                    return false;
            }
        }

        parser.setProgress(-1);
        i = 0;
        parser.setPhase(QObject::tr("Edges"));

        // It's possible to define edges before nodes, so we save
        // processing edges until all the nodes have been visited
        for(const auto* edge : edges)
        {
            parser.setProgress(static_cast<int>((i++ * 100) / edges.size()));

            if(!processEdge(*edge) || parser.cancelled())
                return false;
        }

        edges.clear();
    }

    return true;
}

} // namespace LexyGmlParser

GmlFileParser::GmlFileParser(IUserNodeData* userNodeData, IUserEdgeData* userEdgeData) :
    _userNodeData(userNodeData), _userEdgeData(userEdgeData)
{
    // Add this up front, so that it appears first in the attribute table
    userNodeData->add(nodeNameAttribute());
}

bool GmlFileParser::parse(const QUrl& url, IGraphModel* graphModel)
{
    Q_ASSERT(graphModel != nullptr);
    if(graphModel == nullptr)
        return false;

    const QString localFile = url.toLocalFile();
    const QFileInfo fileInfo(localFile);

    if(!fileInfo.exists())
        return false;

    if(fileInfo.size() == 0)
    {
        setFailureReason(QObject::tr("File is empty."));
        return false;
    }

    setProgress(-1);

    QFile file(localFile);
    if(!file.open(QIODevice::ReadOnly))
        return false;

    const auto contents = file.readAll();
    file.close();

    if(contents.isEmpty())
        return false;

    const auto size = static_cast<size_t>(contents.size());
    lexyutils::progress_input input(contents.constData(), size);

    input.onPositionChanged([this, size](size_t position)
    {
        setProgress(static_cast<int>((position * 100) / size));
    });

    const auto cancelledFn = [this] { return cancelled(); };
    input.setCancelledFn(cancelledFn);

    setPhase(QObject::tr("Parsing"));

    QString errorDescription;
    const auto result = lexy::parse<LexyGmlParser::grammar::Gml>(input,
        lexyutils::describeFirstError(contents.constData(), errorDescription));

    if(cancelled())
        return false;

    if(!result.is_success())
    {
        setFailureReason(errorDescription);
        return false;
    }

    setPhase(QObject::tr("Building Graph"));
    setProgress(-1);

    return LexyGmlParser::build(*this, result.value(), *graphModel,
        *_userNodeData, *_userEdgeData);
}
