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

#include "attribute.h"

#include "app/configgrammar.h"

#include "shared/graph/igraph.h"
#include "shared/utils/container.h"
#include "shared/utils/json.h"

#include <QObject>
#include <QRegularExpression>
#include <QDebug>

#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace Qt::Literals::StringLiterals;

void Attribute::clearValueFunctions()
{
    _.intNodeIdFn = nullptr;
    _.intEdgeIdFn = nullptr;
    _.intComponentFn = nullptr;

    _.floatNodeIdFn = nullptr;
    _.floatEdgeIdFn = nullptr;
    _.floatComponentFn = nullptr;

    _.stringNodeIdFn = nullptr;
    _.stringEdgeIdFn = nullptr;
    _.stringComponentFn = nullptr;
}

void Attribute::clearMissingFunctions()
{
    _.valueMissingNodeIdFn = nullptr;
    _.valueMissingEdgeIdFn = nullptr;
    _.valueMissingComponentFn = nullptr;
}

void Attribute::clearSetValueFunctions()
{
    _.setValueNodeIdFn = nullptr;
    _.setValueEdgeIdFn = nullptr;
    _.setValueComponentFn = nullptr;
}

IntType Attribute::valueOf(Helper<IntType>, NodeId nodeId) const { return callValueFn(_.intNodeIdFn, nodeId); }
IntType Attribute::valueOf(Helper<IntType>, EdgeId edgeId) const { return callValueFn(_.intEdgeIdFn, edgeId); }
IntType Attribute::valueOf(Helper<IntType>, const IGraphComponent& component) const
{ return callValueFn<IntType, const IGraphComponent&>(_.intComponentFn, component); }

double Attribute::valueOf(Helper<double>, NodeId nodeId) const { return callValueFn(_.floatNodeIdFn, nodeId); }
double Attribute::valueOf(Helper<double>, EdgeId edgeId) const { return callValueFn(_.floatEdgeIdFn, edgeId); }
double Attribute::valueOf(Helper<double>, const IGraphComponent& component) const
{ return callValueFn<double, const IGraphComponent&>(_.floatComponentFn, component); }

QString Attribute::valueOf(Helper<QString>, NodeId nodeId) const { return callValueFn(_.stringNodeIdFn, nodeId); }
QString Attribute::valueOf(Helper<QString>, EdgeId edgeId) const { return callValueFn(_.stringEdgeIdFn, edgeId); }
QString Attribute::valueOf(Helper<QString>, const IGraphComponent& component) const
{ return callValueFn<QString, const IGraphComponent&>(_.stringComponentFn, component); }

bool Attribute::valueMissingOf(NodeId nodeId) const
{
    if(valueFnIsSet(_.valueMissingNodeIdFn))
        return callValueFn(_.valueMissingNodeIdFn, nodeId);

    return false;
}

bool Attribute::valueMissingOf(EdgeId edgeId) const
{
    if(valueFnIsSet(_.valueMissingEdgeIdFn))
        return callValueFn(_.valueMissingEdgeIdFn, edgeId);

    return false;
}

bool Attribute::valueMissingOf(const IGraphComponent& component) const
{
    if(valueFnIsSet(_.valueMissingComponentFn))
        return callValueFn<bool, const IGraphComponent&>(_.valueMissingComponentFn, component);

    return false;
}

Attribute& Attribute::setIntValueFn(ValueFn<IntType, NodeId> valueFn) { clearValueFunctions(); _.intNodeIdFn = valueFn; return *this; }
Attribute& Attribute::setIntValueFn(ValueFn<IntType, EdgeId> valueFn) { clearValueFunctions(); _.intEdgeIdFn = valueFn; return *this; }
Attribute& Attribute::setIntValueFn(ValueFn<IntType, const IGraphComponent&> valueFn) { clearValueFunctions(); _.intComponentFn = valueFn; return *this; }

Attribute& Attribute::setFloatValueFn(ValueFn<double, NodeId> valueFn) { clearValueFunctions(); _.floatNodeIdFn = valueFn; return *this; }
Attribute& Attribute::setFloatValueFn(ValueFn<double, EdgeId> valueFn) { clearValueFunctions(); _.floatEdgeIdFn = valueFn; return *this; }
Attribute& Attribute::setFloatValueFn(ValueFn<double, const IGraphComponent&> valueFn) { clearValueFunctions(); _.floatComponentFn = valueFn; return *this; }

Attribute& Attribute::setStringValueFn(ValueFn<QString, NodeId> valueFn) { clearValueFunctions(); _.stringNodeIdFn = valueFn; return *this; }
Attribute& Attribute::setStringValueFn(ValueFn<QString, EdgeId> valueFn) { clearValueFunctions(); _.stringEdgeIdFn = valueFn; return *this; }
Attribute& Attribute::setStringValueFn(ValueFn<QString, const IGraphComponent&> valueFn) { clearValueFunctions(); _.stringComponentFn = valueFn; return *this; }

Attribute& Attribute::setValueMissingFn(ValueFn<bool, NodeId> missingFn)
{
    clearMissingFunctions();
    _.valueMissingNodeIdFn = missingFn;
    if(elementType() != ElementType::Node)
        qDebug() << "Setting value missing function with mismatched element type";
    return *this;
}

Attribute& Attribute::setValueMissingFn(ValueFn<bool, EdgeId> missingFn)
{
    clearMissingFunctions();
    _.valueMissingEdgeIdFn = missingFn;
    if(elementType() != ElementType::Edge)
        qDebug() << "Setting value missing function with mismatched element type";
    return *this;
}

Attribute& Attribute::setValueMissingFn(ValueFn<bool, const IGraphComponent&> missingFn)
{
    clearMissingFunctions();
    _.valueMissingComponentFn = missingFn;
    if(elementType() != ElementType::Component)
        qDebug() << "Setting value missing function with mismatched element type";
    return *this;
}

Attribute& Attribute::setSetValueFn(SetValueFn<NodeId> setValueFn)
{
    clearSetValueFunctions();
    _.setValueNodeIdFn = setValueFn;
    if(elementType() != ElementType::Node)
        qDebug() << "Setting set value function with mismatched element type";
    return *this;
}

Attribute& Attribute::setSetValueFn(SetValueFn<EdgeId> setValueFn)
{
    clearSetValueFunctions();
    _.setValueEdgeIdFn = setValueFn;
    if(elementType() != ElementType::Edge)
        qDebug() << "Setting set value function with mismatched element type";
    return *this;
}

Attribute& Attribute::setSetValueFn(SetValueFn<const IGraphComponent&> setValueFn)
{
    clearSetValueFunctions();
    _.setValueComponentFn = setValueFn;
    if(elementType() != ElementType::Component)
        qDebug() << "Setting set value function with mismatched element type";
    return *this;
}

Attribute::Type Attribute::type() const
{
    if(valueFnIsSet(_.intNodeIdFn))         return Type::IntNode;
    if(valueFnIsSet(_.intEdgeIdFn))         return Type::IntEdge;
    if(valueFnIsSet(_.intComponentFn))      return Type::IntComponent;

    if(valueFnIsSet(_.floatNodeIdFn))       return Type::FloatNode;
    if(valueFnIsSet(_.floatEdgeIdFn))       return Type::FloatEdge;
    if(valueFnIsSet(_.floatComponentFn))    return Type::FloatComponent;

    if(valueFnIsSet(_.stringNodeIdFn))      return Type::StringNode;
    if(valueFnIsSet(_.stringEdgeIdFn))      return Type::StringEdge;
    if(valueFnIsSet(_.stringComponentFn))   return Type::StringComponent;

    return Type::Unknown;
}

void Attribute::disableAutoRange()
{
    _.flags.reset(AttributeFlag::AutoRange);
}

bool Attribute::hasMissingValues() const
{
    switch(elementType())
    {
    case ElementType::Node:         return valueFnIsSet(_.valueMissingNodeIdFn);
    case ElementType::Edge:         return valueFnIsSet(_.valueMissingEdgeIdFn);
    case ElementType::Component:    return valueFnIsSet(_.valueMissingComponentFn);
    default:                        return false;
    }

    return false;
}

void Attribute::setValueOf(NodeId nodeId, const QString& value) const
{
    Q_ASSERT(_.setValueNodeIdFn != nullptr);

    if(_.setValueNodeIdFn != nullptr)
        _.setValueNodeIdFn(nodeId, value);
}

void Attribute::setValueOf(EdgeId edgeId, const QString& value) const
{
    Q_ASSERT(_.setValueEdgeIdFn != nullptr);

    if(_.setValueEdgeIdFn != nullptr)
        _.setValueEdgeIdFn(edgeId, value);
}

void Attribute::setValueOf(const IGraphComponent& graphComponent, const QString& value) const
{
    Q_ASSERT(_.setValueComponentFn != nullptr);

    if(_.setValueComponentFn != nullptr)
        _.setValueComponentFn(graphComponent, value);
}

ValueType Attribute::valueType() const
{
    switch(type())
    {
    case Type::IntNode:
    case Type::IntEdge:
    case Type::IntComponent:
        return ValueType::Int;

    case Type::FloatNode:
    case Type::FloatEdge:
    case Type::FloatComponent:
        return ValueType::Float;

    case Type::StringNode:
    case Type::StringEdge:
    case Type::StringComponent:
        return ValueType::String;

    default: return ValueType::Unknown;
    }
}

ElementType Attribute::elementType() const
{
    switch(type())
    {
    case Type::IntNode:
    case Type::FloatNode:
    case Type::StringNode:
        return ElementType::Node;

    case Type::IntEdge:
    case Type::FloatEdge:
    case Type::StringEdge:
        return ElementType::Edge;

    case Type::IntComponent:
    case Type::FloatComponent:
    case Type::StringComponent:
        return ElementType::Component;

    default:
        return ElementType::None;
    }
}

bool Attribute::editable() const
{
    return _.setValueNodeIdFn != nullptr ||
        _.setValueEdgeIdFn != nullptr ||
        _.setValueComponentFn != nullptr;
}

bool Attribute::isValid() const
{
    return type() != Type::Unknown;
}

QString Attribute::parameterValue() const
{
    const int numValidValues = static_cast<int>(_.validParameterValues.size());

    // Parameter not yet set
    if(_.parameterIndex < 0 || _.parameterIndex >= numValidValues)
        return {};

    return _.validParameterValues.at(_.parameterIndex);
}

bool Attribute::setParameterValue(const QString& value)
{
    if(!_.validParameterValues.contains(value))
        return false;

    _.parameterIndex = u::indexOf(_.validParameterValues, value);
    return true;
}

bool Attribute::hasParameter() const
{
    return !_.validParameterValues.empty();
}

QStringList Attribute::validParameterValues() const
{
    return _.validParameterValues;
}

IAttribute& Attribute::setValidParameterValues(const QStringList& values)
{
    _.validParameterValues = values;
    return *this;
}

bool AttributeRange<IntType>::hasMin() const { return _attribute->_.intMin != std::numeric_limits<IntType>::max(); }
bool AttributeRange<IntType>::hasMax() const { return _attribute->_.intMax != std::numeric_limits<IntType>::lowest(); }
bool AttributeRange<IntType>::hasRange() const { return hasMin() && hasMax(); }

IntType AttributeRange<IntType>::min() const { return hasMin() ? _attribute->_.intMin : std::numeric_limits<IntType>::lowest(); }
IntType AttributeRange<IntType>::max() const { return hasMax() ? _attribute->_.intMax : std::numeric_limits<IntType>::max(); }
IAttribute& AttributeRange<IntType>::setMin(IntType min) { _attribute->_.intMin = min; _attribute->disableAutoRange(); return *_attribute; }
IAttribute& AttributeRange<IntType>::setMax(IntType max) { _attribute->_.intMax = max; _attribute->disableAutoRange(); return *_attribute; }

bool AttributeRange<double>::hasMin() const { return _attribute->_.floatMin != std::numeric_limits<double>::max(); }
bool AttributeRange<double>::hasMax() const { return _attribute->_.floatMax != std::numeric_limits<double>::lowest(); }
bool AttributeRange<double>::hasRange() const { return hasMin() && hasMax(); }

double AttributeRange<double>::min() const { return hasMin() ? _attribute->_.floatMin : std::numeric_limits<double>::lowest(); }
double AttributeRange<double>::max() const { return hasMax() ? _attribute->_.floatMax : std::numeric_limits<double>::max(); }
IAttribute& AttributeRange<double>::setMin(double min) { _attribute->_.floatMin = min; _attribute->disableAutoRange(); return *_attribute; }
IAttribute& AttributeRange<double>::setMax(double max) { _attribute->_.floatMax = max; _attribute->disableAutoRange(); return *_attribute; }

bool AttributeNumericRange::hasMin() const
{
    switch(_attribute->valueType())
    {
    case ValueType::Int: return _attribute->_intRange.hasMin();
    case ValueType::Float: return _attribute->_floatRange.hasMin();
    default: return false;
    }
}

bool AttributeNumericRange::hasMax() const
{
    switch(_attribute->valueType())
    {
    case ValueType::Int: return _attribute->_intRange.hasMax();
    case ValueType::Float: return _attribute->_floatRange.hasMax();
    default: return false;
    }
}

bool AttributeNumericRange::hasRange() const
{
    switch(_attribute->valueType())
    {
    case ValueType::Int: return _attribute->_intRange.hasRange();
    case ValueType::Float: return _attribute->_floatRange.hasRange();
    default: return false;
    }
}

double AttributeNumericRange::min() const
{
    switch(_attribute->valueType())
    {
    case ValueType::Int: return static_cast<double>(_attribute->_intRange.min());
    case ValueType::Float: return _attribute->_floatRange.min();
    default: return std::numeric_limits<double>::max();
    }
}

double AttributeNumericRange::max() const
{
    switch(_attribute->valueType())
    {
    case ValueType::Int: return static_cast<double>(_attribute->_intRange.max());
    case ValueType::Float: return _attribute->_floatRange.max();
    default: return std::numeric_limits<double>::lowest();
    }
}

IAttribute& AttributeNumericRange::setMin(double min)
{
    switch(_attribute->valueType())
    {
    case ValueType::Int: _attribute->_intRange.setMin(static_cast<IntType>(min)); break;
    case ValueType::Float: _attribute->_floatRange.setMin(min); break;
    default: break;
    }

    return *_attribute;
}

IAttribute& AttributeNumericRange::setMax(double max)
{
    switch(_attribute->valueType())
    {
    case ValueType::Int: _attribute->_intRange.setMax(static_cast<IntType>(max)); break;
    case ValueType::Float: _attribute->_floatRange.setMax(max); break;
    default: break;
    }

    return *_attribute;
}

Attribute::Name Attribute::parseAttributeName(QString name)
{
    const QString sourceString = u"source."_s;
    const QString targetString = u"target."_s;

    EdgeNodeType type = EdgeNodeType::None;

    // Strip off leading $, if present
    if(name.startsWith('$'))
        name.remove(0, 1);

    if(name.startsWith(sourceString))
    {
        type = EdgeNodeType::Source;
        name = name.mid(sourceString.length());
    }
    else if(name.startsWith(targetString))
    {
        type = EdgeNodeType::Target;
        name = name.mid(targetString.length());
    }

    // The first dot that isn't within quotes separates the name from its parameter
    qsizetype dotIndex = -1;
    bool quoted = false;
    for(qsizetype i = 0; i < name.size() && dotIndex < 0; i++)
    {
        if(quoted && name.at(i) == '\\')
            i++;
        else if(name.at(i) == '"')
            quoted = !quoted;
        else if(!quoted && name.at(i) == '.')
            dotIndex = i;
    }

    QString parameter;
    if(dotIndex >= 0)
    {
        parameter = name.mid(dotIndex + 1);
        name = name.mid(0, dotIndex);
    }

    const auto unquoted = [](const QString& text)
    {
        if(text.size() < 2 || !text.startsWith('"') || !text.endsWith('"'))
            return text;

        return LexyConfigGrammar::unescaped(text.mid(1, text.size() - 2));
    };

    return {._type = type, ._name = unquoted(name), ._parameter = unquoted(parameter)};
}

QString Attribute::attributeNameForExpression(const QString& name)
{
    const auto parsedAttributeName = parseAttributeName(name);

    QString prefix;
    switch(parsedAttributeName._type)
    {
    case EdgeNodeType::Source: prefix = u"source."_s; break;
    case EdgeNodeType::Target: prefix = u"target."_s; break;
    default: break;
    }

    QString postfix;
    if(!parsedAttributeName._parameter.isEmpty())
        postfix = u".%1"_s.arg(LexyConfigGrammar::stringForExpression(parsedAttributeName._parameter));

    return u"%1%2%3"_s.arg(prefix, LexyConfigGrammar::stringForExpression(parsedAttributeName._name), postfix);
}

Attribute Attribute::edgeNodesAttribute(const IGraph& graph, const Attribute& nodeAttribute,
                                        Attribute::EdgeNodeType edgeNodeType)
{
    if(nodeAttribute.elementType() != ElementType::Node)
        return {};

    Attribute attribute = nodeAttribute;

    NodeId(IEdge::*pFn)() const = nullptr;

    switch(edgeNodeType)
    {
    case Attribute::EdgeNodeType::None:   return {};
    case Attribute::EdgeNodeType::Source: pFn = &IEdge::sourceId; break;
    case Attribute::EdgeNodeType::Target: pFn = &IEdge::targetId; break;
    }

    switch(nodeAttribute.valueType())
    {
    case ValueType::Int:
        attribute.setIntValueFn([nodeAttribute, pFn, &graph](EdgeId edgeId)
        {
            auto nodeId = (graph.edgeById(edgeId).*pFn)();
            return nodeAttribute.valueOf<IntType>(nodeId);
        });
        break;

    case ValueType::Float:
        attribute.setFloatValueFn([nodeAttribute, pFn, &graph](EdgeId edgeId)
        {
            auto nodeId = (graph.edgeById(edgeId).*pFn)();
            return nodeAttribute.valueOf<double>(nodeId);
        });
        break;

    case ValueType::String:
        attribute.setStringValueFn([nodeAttribute, pFn, &graph](EdgeId edgeId)
        {
            auto nodeId = (graph.edgeById(edgeId).*pFn)();
            return nodeAttribute.valueOf<QString>(nodeId);
        });
        break;

    default: return {};
    }

    return attribute;
}

QString Attribute::prettify(QString name)
{
    static const QRegularExpression sourceRe(u"^source"_s);
    static const QRegularExpression targetRe(u"^target"_s);

    name = name.replace(u"$"_s, u""_s);
    name = name.replace(u"\""_s, u""_s);
    name = name.replace(sourceRe, u"Source"_s);
    name = name.replace(targetRe, u"Target"_s);
    name = name.replace(u"."_s, u" › "_s);

    return name;
}

QString Attribute::displayValue(const QString& value) const
{
    return _.displayValueFns._displayValue ? _.displayValueFns._displayValue(value) : value;
}

QString Attribute::storedValue(const QString& displayValue) const
{
    return _.displayValueFns._storedValue ? _.displayValueFns._storedValue(displayValue) : displayValue;
}

Attribute::DisplayValueFns Attribute::numberedDisplayValueFns(const QString& prefix, const QString& displayTemplate)
{
    const auto numberOf = [](const QString& text, const QString& before, const QString& after) -> std::optional<int>
    {
        if(!text.startsWith(before) || !text.endsWith(after) || text.size() <= before.size() + after.size())
            return std::nullopt;

        bool isNumber = false;
        auto number = text.mid(before.size(), text.size() - before.size() - after.size()).toInt(&isNumber);

        return isNumber ? std::optional<int>(number) : std::nullopt;
    };

    // The text either side of the number when shown
    const auto placeholderIndex = displayTemplate.indexOf(u"%1"_s);
    const auto displayBefore = displayTemplate.left(placeholderIndex);
    const auto displayAfter = placeholderIndex >= 0 ? displayTemplate.mid(placeholderIndex + 2) : QString();

    return
    {
        ._displayValue = [prefix, displayTemplate, numberOf](const QString& value)
        {
            auto number = numberOf(value, prefix, {});
            return number ? displayTemplate.arg(*number) : value;
        },
        ._storedValue = [prefix, displayBefore, displayAfter, numberOf](const QString& displayValue)
        {
            auto number = numberOf(displayValue, displayBefore, displayAfter);
            return number ? prefix + QString::number(*number) : displayValue;
        }
    };
}

Attribute::DisplayValueFns Attribute::mappedDisplayValueFns(const std::map<QString, QString>& displayValues)
{
    return
    {
        ._displayValue = [displayValues](const QString& value)
        {
            return displayValues.contains(value) ? displayValues.at(value) : value;
        },
        ._storedValue = [displayValues](const QString& displayValue)
        {
            const auto it = std::ranges::find_if(displayValues,
                [&displayValue](const auto& pair) { return pair.second == displayValue; });

            return it != displayValues.end() ? it->first : displayValue;
        }
    };
}

QString Attribute::fullyQualifiedDisplayName(const QString& name,
    const std::function<QString(const QString&)>& displayNameOf)
{
    const auto attributeName = parseAttributeName(name);
    auto displayName = displayNameOf(attributeName._name);

    if(!attributeName._parameter.isEmpty())
        displayName = QObject::tr("%1 › %2").arg(displayName, attributeName._parameter);

    switch(attributeName._type)
    {
    case EdgeNodeType::Source: return QObject::tr("Source › %1").arg(displayName);
    case EdgeNodeType::Target: return QObject::tr("Target › %1").arg(displayName);
    default: break;
    }

    return displayName;
}

json Attribute::save(const IGraph& graph) const
{
    if(editable())
        return {};

    Q_ASSERT(!hasParameter() && metaData().isEmpty());

    json jsonObject;

    const auto saveValues = [&](const auto& elementIds)
    {
        json values = json::array();
        std::vector<int> missing;

        for(auto elementId : elementIds)
        {
            const auto index = static_cast<size_t>(elementId);

            switch(valueType())
            {
            case ValueType::Int:    values[index] = valueOf<IntType>(elementId); break;
            case ValueType::Float:  values[index] = jsonFrom(valueOf<double>(elementId)); break;
            case ValueType::String: values[index] = valueOf<QString>(elementId); break;
            default: break;
            }

            if(valueMissingOf(elementId))
                missing.push_back(static_cast<int>(elementId));
        }

        jsonObject["values"] = std::move(values);

        if(hasMissingValues())
            jsonObject["missing"] = missing;
    };

    switch(elementType())
    {
    case ElementType::Node: saveValues(graph.nodeIds()); break;
    case ElementType::Edge: saveValues(graph.edgeIds()); break;
    default: return {};
    }

    jsonObject["valueType"] = static_cast<int>(valueType());
    jsonObject["elementType"] = static_cast<int>(elementType());
    jsonObject["flags"] = static_cast<int>(flags());
    jsonObject["intMin"] = _.intMin;
    jsonObject["intMax"] = _.intMax;
    jsonObject["floatMin"] = jsonFrom(_.floatMin);
    jsonObject["floatMax"] = jsonFrom(_.floatMax);
    jsonObject["userDefined"] = _.userDefined;
    jsonObject["displayName"] = _.displayName;
    jsonObject["description"] = _.description;

    return jsonObject;
}

bool Attribute::load(const json& jsonObject)
{
    const auto valueFnFromJson = []<typename T, typename E>(const json& jsonValues)
    {
        std::vector<T> values;
        values.reserve(jsonValues.size());

        for(const auto& jsonValue : jsonValues)
        {
            if(jsonValue.is_null())
                values.emplace_back();
            else if constexpr(std::is_same_v<T, double>)
                values.push_back(parseJsonFrom(jsonValue));
            else
                values.push_back(jsonValue.get<T>());
        }

        // Shared, as attributes are copied frequently
        return [values = std::make_shared<const std::vector<T>>(std::move(values))](E elementId)
        {
            const auto index = static_cast<size_t>(elementId);
            return index < values->size() ? values->at(index) : T{};
        };
    };

    const auto loadValues = [&]<typename E>
    {
        const auto& values = jsonObject.at("values");

        switch(static_cast<ValueType>(jsonObject.at("valueType").get<int>()))
        {
        case ValueType::Int:    setIntValueFn(valueFnFromJson.operator()<IntType, E>(values)); break;
        case ValueType::Float:  setFloatValueFn(valueFnFromJson.operator()<double, E>(values)); break;
        case ValueType::String: setStringValueFn(valueFnFromJson.operator()<QString, E>(values)); break;
        default: return false;
        }

        if(jsonObject.contains("missing"))
        {
            const auto missing = std::make_shared<const std::unordered_set<int>>(
                jsonObject.at("missing").get<std::unordered_set<int>>());

            setValueMissingFn([missing](E elementId) { return missing->contains(static_cast<int>(elementId)); });
        }

        return true;
    };

    bool success = false;

    switch(static_cast<ElementType>(jsonObject.at("elementType").get<int>()))
    {
    case ElementType::Node: success = loadValues.operator()<NodeId>(); break;
    case ElementType::Edge: success = loadValues.operator()<EdgeId>(); break;
    default: break;
    }

    if(!success)
        return false;

    _.flags = static_cast<AttributeFlag>(jsonObject.at("flags").get<int>());
    _.intMin = jsonObject.at("intMin").get<IntType>();
    _.intMax = jsonObject.at("intMax").get<IntType>();
    _.floatMin = parseJsonFrom(jsonObject.at("floatMin"));
    _.floatMax = parseJsonFrom(jsonObject.at("floatMax"));
    _.userDefined = jsonObject.at("userDefined").get<bool>();
    _.displayName = jsonObject.at("displayName").get<QString>();
    _.description = jsonObject.at("description").get<QString>();

    return true;
}
