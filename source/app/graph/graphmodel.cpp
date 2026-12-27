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

#include "graphmodel.h"

#include "shared/loading/userelementdata.h"
#include "app/preferences.h"

#include "limitconstants.h"

#include "app/graph/mutablegraph.h"

#include "app/layout/nodepositions.h"

#include "app/application.h"

#include "app/ui/document.h"
#include "app/ui/selectionmanager.h"
#include "app/ui/searchmanager.h"

#include "app/transform/transformedgraph.h"
#include "app/transform/transforminfo.h"
#include "app/transform/graphtransform.h"
#include "app/transform/graphtransformconfigparser.h"

#include "app/ui/visualisations/visualisationchannel.h"

#include "app/ui/visualisations/visualisationconfigparser.h"
#include "app/ui/visualisations/visualisationbuilder.h"
#include "app/ui/visualisations/visualisationinfo.h"
#include "app/ui/visualisations/elementvisual.h"
#include "app/ui/visualisations/textvisual.h"

#include "shared/plugins/iplugin.h"

#include "shared/utils/container_combine.h"
#include "shared/utils/utils.h"
#include "shared/utils/pair_iterator.h"
#include "shared/utils/flags.h"
#include "shared/utils/string.h"
#include "shared/utils/scopetimer.h"

#include <QColor>
#include <QDebug>
#include <QList>
#include <QRegularExpression>
#include <QMetaType>
#include <QtGlobal>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <mutex>
#include <optional>
#include <set>
#include <shared_mutex>
#include <utility>
#include <vector>

using namespace Qt::Literals::StringLiterals;

using NodeVisuals = NodeArray<ElementVisual>;
using EdgeVisuals = EdgeArray<ElementVisual>;

static void updateTextVisualPositions(TextVisuals& textVisuals, const NodePositions& nodePositions)
{
    // Hold the positions still so that every text visual is placed
    // from the same iteration of the layout
    const std::unique_lock<const NodePositions> lock(nodePositions);

    for(auto& [componentId, textVisuals_] : textVisuals)
    {
        for(auto& textVisual : textVisuals_)
            textVisual.updatePositions(nodePositions);
    }
}

class GraphModelImpl
{
    friend class GraphModel;
    friend class AttributeChangesTracker;

public:
    GraphModelImpl(GraphModel& graphModel, Application* application) :
        _application(application),
        _transformedGraph(graphModel, _graph),
        _nodePositions(_graph),
        _nodeVisuals(_graph),
        _edgeVisuals(_graph),
        _mappedNodeVisuals(_graph),
        _mappedEdgeVisuals(_graph),
        _nodeNames(_graph)
    {
        _userNodeData.initialise(_graph);
        _userEdgeData.initialise(_graph);
    }

private:
    Application* _application;

    MutableGraph _graph;
    TransformedGraph _transformedGraph;
    TransformInfosMap _transformInfos;
    NodePositions _nodePositions;

    std::atomic<float> _nodeSize = u::pref(u"visuals/defaultNormalNodeSize"_s).toFloat();
    std::atomic<float> _edgeSize = u::pref(u"visuals/defaultNormalEdgeSize"_s).toFloat();
    std::atomic<float> _textSize = LimitConstants::defaultTextSize();

    NodeVisuals _nodeVisuals;
    EdgeVisuals _edgeVisuals;

    // Held exclusively while anything writes to the visuals, and shared by plugins that read
    // them, and by the renderer as it starts; after that it relies on the scene update being
    // disabled instead
    mutable std::shared_mutex _visualsMutex;
    NodeVisuals _mappedNodeVisuals;
    EdgeVisuals _mappedEdgeVisuals;
    QStringList _visualisedAttributeNames;
    VisualisationInfosMap _visualisationInfos;

    TextVisuals _newTextVisuals;
    TextVisuals _textVisuals;
    mutable std::mutex _textVisualsMutex;

    NodeArray<QString> _nodeNames;

    UserNodeData _userNodeData;
    UserEdgeData _userEdgeData;

    PreferencesWatcher _preferencesWatcher;

    std::map<QString, Attribute> _attributes;

    struct AttributeIdentity
    {
        QString _name;
        ValueType _valueType;
        ElementType _elementType;

        AttributeIdentity(const QString& name,
            ValueType valueType, ElementType elementType) :
            _name(name), _valueType(valueType), _elementType(elementType)
        {}

        bool operator==(const AttributeIdentity& other) const
        {
            return _name == other._name &&
                _valueType == other._valueType &&
                _elementType == other._elementType;
        }
    };

    std::vector<AttributeIdentity> _previousAttributeIdentities;

    auto currentAttributeIdentities() const
    {
        std::vector<AttributeIdentity> attributeIdentities;
        attributeIdentities.reserve(_attributes.size());

        std::ranges::transform(_attributes, std::back_inserter(attributeIdentities), [](const auto& attribute)
        {
            return AttributeIdentity(attribute.first,
                attribute.second.valueType(),
                attribute.second.elementType());
        });

        return attributeIdentities;
    }

    QStringList _removedDynamicAttributeNames;
    QStringList _changedDynamicAttributeNames;

    void updateSharedAttributeValues(Attribute& attribute) const
    {
        if(!attribute.testFlag(AttributeFlag::FindShared))
            return;

        if(attribute.elementType() == ElementType::Node)
            attribute.updateSharedValuesForElements(_transformedGraph.nodeIds());
        else if(attribute.elementType() == ElementType::Edge)
            attribute.updateSharedValuesForElements(_transformedGraph.edgeIds());
        else if(attribute.elementType() == ElementType::Component)
            qDebug() << "updateSharedAttributeValues called on component attribute";
    }

    // Slightly hacky state variable that tracks whether or not a edge text
    // visualisation is present. This is required so that we can show a warning
    // to the user, if they have edge text enabled, but do not have a
    // corresponding visualisation
    std::atomic_bool _hasValidEdgeTextVisualisation = false;

    std::atomic_bool _transformRebuildRequired = false;
    std::atomic_bool _visualisationRebuildRequired = false;

    NodeIdSet _selectedNodeIds;
    NodeIdSet _foundNodeIds;
    NodeIdSet _highlightedNodeIds;
    bool _nodesMaskActive = false;

    struct PendingVisualUpdate
    {
        bool _full = false; // Something that every element's visual depends on has changed
        bool _force = false;

        std::optional<NodeIdSet> _selectedNodeIds;
        std::optional<bool> _nodesMaskActive;
        std::optional<NodeIdSet> _foundNodeIds;
        std::optional<NodeIdSet> _highlightedNodeIds;
    };

    std::mutex _pendingVisualUpdateMutex;
    PendingVisualUpdate _pendingVisualUpdate;

    template<typename Fn>
    void requestVisualUpdate(const Fn& fn)
    {
        const std::unique_lock<std::mutex> lock(_pendingVisualUpdateMutex);
        fn(_pendingVisualUpdate);
    }

    void requestFullVisualUpdate()
    {
        requestVisualUpdate([](auto& pending) { pending._full = true; });
    }

    std::set<AttributeChangesTracker*> _attributeChangesTrackers;
};

namespace
{
AttributeDeclaration nodeDegreeAttribute()              { return {._name = u"NodeDegree"_s,                 ._displayName = QObject::tr("Node Degree")}; }
AttributeDeclaration nodeInDegreeAttribute()            { return {._name = u"NodeInDegree"_s,               ._displayName = QObject::tr("Node In Degree")}; }
AttributeDeclaration nodeOutDegreeAttribute()           { return {._name = u"NodeOutDegree"_s,              ._displayName = QObject::tr("Node Out Degree")}; }
AttributeDeclaration nodeMultiplicityAttribute()        { return {._name = u"NodeMultiplicity"_s,           ._displayName = QObject::tr("Node Multiplicity")}; }
AttributeDeclaration edgeMultiplicityAttribute()        { return {._name = u"EdgeMultiplicity"_s,           ._displayName = QObject::tr("Edge Multiplicity")}; }
AttributeDeclaration componentSizeAttribute()           { return {._name = u"ComponentSize"_s,              ._displayName = QObject::tr("Component Size")}; }
AttributeDeclaration nodeComponentIdentifierAttribute() { return {._name = u"NodeComponentIdentifier"_s,    ._displayName = QObject::tr("Node Component Identifier")}; }
AttributeDeclaration edgeComponentIdentifierAttribute() { return {._name = u"EdgeComponentIdentifier"_s,    ._displayName = QObject::tr("Edge Component Identifier")}; }
} // namespace

AttributeDeclarations GraphModel::attributeDeclarations()
{
    return
    {
        nodeDegreeAttribute(),
        nodeInDegreeAttribute(),
        nodeOutDegreeAttribute(),
        nodeMultiplicityAttribute(),
        edgeMultiplicityAttribute(),
        componentSizeAttribute(),
        nodeComponentIdentifierAttribute(),
        edgeComponentIdentifierAttribute()
    };
}

GraphModel::GraphModel(Application* application, IPlugin* plugin) :
    _(std::make_unique<GraphModelImpl>(*this, application)),
    _graphTransformsAreChanging(false),
    _plugin(plugin)
{
    qRegisterMetaType<VisualChangeFlags>("VisualChangeFlags");

    connect(&_->_transformedGraph, &Graph::nodeRemoved, [this](const Graph*, NodeId nodeId)
    {
        const std::unique_lock<std::shared_mutex> lock(_->_visualsMutex);
        _->_nodeVisuals[nodeId]._state = VisualFlags::None;
    });
    connect(&_->_transformedGraph, &Graph::edgeRemoved, [this](const Graph*, EdgeId edgeId)
    {
        const std::unique_lock<std::shared_mutex> lock(_->_visualsMutex);
        _->_edgeVisuals[edgeId]._state = VisualFlags::None;
    });

    connect(&_->_graph, &Graph::graphChanged, this, &GraphModel::onMutableGraphChanged, Qt::DirectConnection);

    connect(&_->_transformedGraph, &Graph::graphWillChange, this, &GraphModel::onTransformedGraphWillChange, Qt::DirectConnection);
    connect(&_->_transformedGraph, &Graph::graphChanged, this, &GraphModel::onTransformedGraphChanged, Qt::DirectConnection);
    connect(&_->_transformedGraph, &TransformedGraph::attributeValuesChanged,
    [this](const QStringList& attributeNames)
    {
        _->_changedDynamicAttributeNames = attributeNames;
    });

    connect(&_->_userNodeData, &UserData::vectorValuesChanged, [this](const QString& vectorName)
    {
        const auto attributeName = _->_userNodeData.exposedAttributeName(vectorName);
        if(attributeName.isEmpty())
            return;

        for(auto* tracker : _->_attributeChangesTrackers)
            tracker->change(attributeName);
    });

    connect(&_->_userEdgeData, &UserData::vectorValuesChanged, [this](const QString& vectorName)
    {
        const auto attributeName = _->_userEdgeData.exposedAttributeName(vectorName);
        if(attributeName.isEmpty())
            return;

        for(auto* tracker : _->_attributeChangesTrackers)
            tracker->change(attributeName);
    });

    connect(this, &GraphModel::attributesChanged, this, &GraphModel::onAttributesChanged, Qt::DirectConnection);

    connect(&_->_preferencesWatcher, &PreferencesWatcher::preferenceChanged,
        this, &GraphModel::onPreferenceChanged);

    GraphModel::createAttribute(nodeDegreeAttribute())
        .setIntValueFn([this](NodeId nodeId) { return _->_transformedGraph.nodeById(nodeId).degree(); })
        .intRange().setMin(0)
        .setDescription(tr("A node's degree is its number of incident edges."));

    if(directed())
    {
        GraphModel::createAttribute(nodeInDegreeAttribute())
            .setIntValueFn([this](NodeId nodeId) { return _->_transformedGraph.nodeById(nodeId).inDegree(); })
            .intRange().setMin(0)
            .setDescription(tr("A node's in degree is its number of inbound edges."));

        GraphModel::createAttribute(nodeOutDegreeAttribute())
            .setIntValueFn([this](NodeId nodeId) { return _->_transformedGraph.nodeById(nodeId).outDegree(); })
            .intRange().setMin(0)
            .setDescription(tr("A node's out degree is its number of outbound edges."));
    }

    GraphModel::createAttribute(nodeMultiplicityAttribute())
        .setIntValueFn([this](NodeId nodeId) { return _->_transformedGraph.multiplicityOf(nodeId); })
        .intRange().setMin(0)
        .setDescription(tr("A node's multiplicity is how many nodes it represents."));

    GraphModel::createAttribute(edgeMultiplicityAttribute())
        .setIntValueFn([this](EdgeId edgeId) { return _->_transformedGraph.multiplicityOf(edgeId); })
        .intRange().setMin(0)
        .setDescription(tr("An edge's multiplicity is how many edges it represents."));

    GraphModel::createAttribute(componentSizeAttribute())
        .setIntValueFn([](const IGraphComponent& component) { return static_cast<int>(component.numNodes()); })
        .intRange().setMin(1)
        .setDescription(tr("Component Size refers to the number of nodes the component contains."));

    GraphModel::createAttribute(nodeComponentIdentifierAttribute())
        .setStringValueFn([this](NodeId nodeId)
        {
            return u"Component %1"_s.arg(static_cast<int>(_->_transformedGraph.componentIdOfNode(nodeId) + 1));
        })
        .setDisplayValueFns(Attribute::numberedDisplayValueFns(u"Component "_s, tr("Component %1")))
        .setDescription(tr("A node's component identifier indicates which component it is part of."))
        .setFlag(AttributeFlag::DisableDuringTransform);

    GraphModel::createAttribute(edgeComponentIdentifierAttribute())
        .setStringValueFn([this](EdgeId edgeId)
        {
            return u"Component %1"_s.arg(static_cast<int>(_->_transformedGraph.componentIdOfEdge(edgeId) + 1));
        })
        .setDisplayValueFns(Attribute::numberedDisplayValueFns(u"Component "_s, tr("Component %1")))
        .setDescription(tr("An edge's component identifier indicates which component it is part of."))
        .setFlag(AttributeFlag::DisableDuringTransform);
}

// Only here so that we can have a unique_ptr to GraphModelImpl
GraphModel::~GraphModel() = default;

void GraphModel::removeDynamicAttributes()
{
    QStringList dynamicAttributeNames;

    for(const auto& attributePair : _->_attributes)
    {
        if(attributePair.second.testFlag(AttributeFlag::Dynamic))
            dynamicAttributeNames.append(attributePair.first);
    }

    for(const auto& attributeName : dynamicAttributeNames)
    {
        _->_removedDynamicAttributeNames.append(attributeName);
        _->_attributes.erase(attributeName);
    }
}

QString GraphModel::normalisedAttributeName(QString attribute, const QString& clashHint) const
{
    // Dots in attribute names are disallowed as they conflict with
    // the dot syntax for parameterised attributes
    attribute.replace('.', '_');

    QString newAttribute = u::findUniqueName(_->_attributes, attribute);

    if(newAttribute != attribute && !clashHint.isEmpty())
        newAttribute = u::findUniqueName(_->_attributes, clashHint.arg(attribute));

    return newAttribute;
}

IMutableGraph& GraphModel::mutableGraphImpl() { return mutableGraph(); }
const IMutableGraph& GraphModel::mutableGraphImpl() const { return mutableGraph(); }
const IGraph& GraphModel::graphImpl() const { return graph(); }


MutableGraph& GraphModel::mutableGraph() { return _->_graph; }
const MutableGraph& GraphModel::mutableGraph() const { return _->_graph; }
const Graph& GraphModel::graph() const { return _->_transformedGraph; }

void GraphModel::setNodeSize(float nodeSize)
{
    _->_nodeSize = nodeSize;
    _->requestFullVisualUpdate();
    scheduleVisualUpdate();
}

void GraphModel::setEdgeSize(float edgeSize)
{
    _->_edgeSize = edgeSize;
    _->requestFullVisualUpdate();
    scheduleVisualUpdate();
}

void GraphModel::setTextSize(float textSize)
{
    _->_textSize = textSize;
    _->requestFullVisualUpdate();
    scheduleVisualUpdate();
}

float GraphModel::nodeSize() const { return _->_nodeSize; }
float GraphModel::edgeSize() const { return _->_edgeSize; }
float GraphModel::textSize() const { return _->_textSize; }

const ElementVisual& GraphModel::nodeVisual(NodeId nodeId) const { return _->_nodeVisuals.at(nodeId); }
const ElementVisual& GraphModel::edgeVisual(EdgeId edgeId) const { return _->_edgeVisuals.at(edgeId); }

void GraphModel::readVisuals(const std::function<void()>& fn) const
{
    const std::shared_lock<std::shared_mutex> lock(_->_visualsMutex);
    fn();
}

void GraphModel::readNodeVisuals(const std::vector<NodeId>& nodeIds,
    const std::function<void(NodeId, const IElementVisual&)>& fn) const
{
    const std::shared_lock<std::shared_mutex> lock(_->_visualsMutex);

    for(const auto nodeId : nodeIds)
    {
        if(!nodeId.isNull())
            fn(nodeId, _->_nodeVisuals.at(nodeId));
    }
}

void GraphModel::readEdgeVisuals(const std::vector<EdgeId>& edgeIds,
    const std::function<void(EdgeId, const IElementVisual&)>& fn) const
{
    const std::shared_lock<std::shared_mutex> lock(_->_visualsMutex);

    for(const auto edgeId : edgeIds)
    {
        if(!edgeId.isNull())
            fn(edgeId, _->_edgeVisuals.at(edgeId));
    }
}

std::vector<ElementVisual> GraphModel::nodeVisuals(const std::vector<NodeId>& nodeIds) const
{
    std::vector<ElementVisual> visuals;
    visuals.reserve(nodeIds.size());

    std::ranges::transform(nodeIds, std::back_inserter(visuals), [this](NodeId nodeId) { return nodeVisual(nodeId); });

    return visuals;
}

std::vector<ElementVisual> GraphModel::edgeVisuals(const std::vector<EdgeId>& edgeIds) const
{
    std::vector<ElementVisual> visuals;
    visuals.reserve(edgeIds.size());

    std::ranges::transform(edgeIds, std::back_inserter(visuals), [this](EdgeId edgeId) { return edgeVisual(edgeId); });

    return visuals;
}

bool GraphModel::hasTextVisuals() const
{
    const std::unique_lock<std::mutex> lock(_->_textVisualsMutex);
    return !_->_textVisuals.empty();
}

void GraphModel::forEachTextVisual(const std::function<void(const TextVisual&)>& fn) const
{
    const std::unique_lock<std::mutex> lock(_->_textVisualsMutex);

    for(const auto& [componentId, textVisuals] : _->_textVisuals)
    {
        for(const auto& textVisual : textVisuals)
            fn(textVisual);
    }
}

void GraphModel::forEachTextVisual(ComponentId componentId,
    const std::function<void(const TextVisual&)>& fn) const
{
    const std::unique_lock<std::mutex> lock(_->_textVisualsMutex);

    const auto it = _->_textVisuals.find(componentId);
    if(it == _->_textVisuals.end())
        return;

    for(const auto& textVisual : it->second)
        fn(textVisual);
}

NodePositions& GraphModel::nodePositions() { return _->_nodePositions; }
const NodePositions& GraphModel::nodePositions() const { return _->_nodePositions; }

const NodeArray<QString>& GraphModel::nodeNames() const { return _->_nodeNames; }
QString GraphModel::nodeName(NodeId nodeId) const { return _->_nodeNames[nodeId]; }
void GraphModel::setNodeName(NodeId nodeId, const QString& name)
{
    _->_nodeNames[nodeId] = name;
    _->requestFullVisualUpdate();
    scheduleVisualUpdate();
}

bool GraphModel::editable() const { return _plugin->editable(); }
bool GraphModel::directed() const { return _plugin->directed(); }

QString GraphModel::pluginName() const { return _plugin->name(); }
QString GraphModel::pluginDisplayName() const { return _plugin->displayName(); }
int GraphModel::pluginDataVersion() const { return _plugin->dataVersion(); }
QString GraphModel::pluginQmlModule() const { return _plugin->qmlModule(); }

bool GraphModel::graphTransformIsValid(const QString& transform) const
{
    GraphTransformConfigParser p;
    const bool parsed = p.parse(transform, "warnOnFailure"_no);

    if(parsed)
    {
        const auto& graphTransformConfig = p.result();

        const auto* factory = transformFactory(graphTransformConfig._action);

        if(factory == nullptr)
            return false;

        if(factory->requiresCondition() && !graphTransformConfig.hasCondition())
            return false;

        return factory->configIsValid(*this, graphTransformConfig);
    }

    return false;
}

QStringList GraphModel::transformsWithMissingParametersSetToDefault(const QStringList& transforms) const
{
    QStringList transformsWithDefaults;

    for(const auto& transform : transforms)
    {
        GraphTransformConfigParser graphTransformConfigParser;

        if(!graphTransformConfigParser.parse(transform))
            continue;

        auto graphTransformConfig = graphTransformConfigParser.result();

        const auto* factory = transformFactory(graphTransformConfig._action);

        // This can happen if the file has transforms that the app doesn't
        if(factory == nullptr)
            continue;

        factory->setMissingParametersToDefault(graphTransformConfig);
        transformsWithDefaults.append(graphTransformConfig.asString());
    }

    return transformsWithDefaults;
}

void GraphModel::buildTransforms(const QStringList& transforms, Progressable* progressable)
{
    _->_transformedGraph.clearTransforms();
    _->_transformInfos.clear();
    for(int index = 0; index < transforms.size(); index++)
    {
        const auto& transform = transforms.at(index);
        GraphTransformConfigParser graphTransformConfigParser;

        if(!graphTransformConfigParser.parse(transform))
            continue;

        const auto& graphTransformConfig = graphTransformConfigParser.result();
        const auto& action = graphTransformConfig._action;

        if(graphTransformConfig.isFlagSet(u"disabled"_s))
            continue;

        const auto* factory = transformFactory(action);

        if(factory == nullptr)
            continue;
        auto graphTransform = factory->create(*this, graphTransformConfig);

        Q_ASSERT(graphTransform != nullptr);
        if(graphTransform != nullptr)
        {
            graphTransform->setIndex(index);
            graphTransform->setConfig(graphTransformConfig);
            graphTransform->setRepeating(graphTransformConfig.isFlagSet(u"repeating"_s));
            graphTransform->setInfo(&_->_transformInfos[index]);
            graphTransform->setProgressable(progressable);
            _->_transformedGraph.addTransform(std::move(graphTransform));
        }
    }

    _->_transformedGraph.enableAutoRebuild();
}

void GraphModel::cancelTransformBuild()
{
    _->_transformedGraph.cancelRebuild();
}

const TransformCache& GraphModel::transformCache() const
{
    return _->_transformedGraph.cache();
}

void GraphModel::setTransformCache(TransformCache&& transformCache)
{
    _->_transformedGraph.setCache(std::move(transformCache));
}

QStringList GraphModel::availableTransformNames() const
{
    QStringList stringList;
    const auto& transformFactories = _->_application->transformFactories();
    stringList.reserve(static_cast<int>(transformFactories.size()));

    for(const auto& [transformName, factory] : transformFactories)
    {
        const auto elementType = factory->elementType();
        const bool attributesAvailable = !availableAttributeNames(elementType, ValueType::All).isEmpty();

        if(elementType == ElementType::None || attributesAvailable)
            stringList.append(transformName);
    }

    return stringList;
}

const GraphTransformFactory* GraphModel::transformFactory(const QString& transformName) const
{
    return _->_application->transformFactory(transformName);
}

QStringList GraphModel::availableAttributeNames(ElementType elementTypes,
    ValueType valueTypes, AttributeFlag skipFlags,
    const QStringList& skipAttributeNames) const
{
    QStringList stringList;

    for(const auto& attribute : _->_attributes)
    {
        if(!Flags<ElementType>(elementTypes).test(attribute.second.elementType()))
            continue;

        if(!Flags<ValueType>(valueTypes).test(attribute.second.valueType()))
            continue;

        if(attribute.second.testFlag(skipFlags))
            continue;

        if(skipAttributeNames.contains(attribute.first))
            continue;

        stringList.append(attribute.first);
    }

    return stringList;
}

QStringList GraphModel::avaliableConditionFnOps(const QString& attributeName) const
{
    QStringList ops;

    if(attributeName.isEmpty() || !_->_attributes.contains(attributeName))
        return ops;

    const auto& attribute = _->_attributes.at(attributeName);
    ops.append(GraphTransformConfigParser::ops(attribute.valueType()));

    if(attribute.hasMissingValues())
        ops.append(GraphTransformConfigParser::opToString(ConditionFnOp::Unary::HasValue));

    return ops;
}

bool GraphModel::hasTransformInfo() const
{
    return !_->_transformInfos.empty();
}

const TransformInfo& GraphModel::transformInfoAtIndex(int index) const
{
    static const TransformInfo nullTransformInfo;

    if(_->_transformInfos.contains(index))
        return _->_transformInfos.at(index);

    return nullTransformInfo;
}

std::map<QString, QString> GraphModel::assignedAttributeNamesAtTransformIndex(int index) const
{
    return _->_transformedGraph.assignedAttributeNamesAtTransformIndex(index);
}

std::vector<QString> GraphModel::addedOrChangedAttributeNamesAtTransformIndex(int index) const
{
    return u::valuesFor(assignedAttributeNamesAtTransformIndex(index));
}

std::vector<QString> GraphModel::addedOrChangedAttributeNamesAtTransformIndexOrLater(int firstIndex) const
{
    std::vector<QString> attributeNames;

    for(int index = firstIndex; std::cmp_less(index, _->_transformedGraph.numTransforms()); index++)
    {
        auto addedOrChangedAttributeNames = addedOrChangedAttributeNamesAtTransformIndex(index);
        attributeNames.insert(attributeNames.end(),
            addedOrChangedAttributeNames.begin(), addedOrChangedAttributeNames.end());
    }

    return attributeNames;
}

ValueType GraphModel::valueTypeOfTransformAttributeName(const QString& attributeName) const
{
    for(const auto& [transformName, factory] : _->_application->transformFactories())
    {
        const auto& defaultVisualisations = factory->defaultVisualisations();
        const auto v = std::ranges::find(defaultVisualisations, attributeName, &DefaultVisualisation::_attributeName);

        if(v != defaultVisualisations.end())
            return v->_attributeValueType;
    }

    return ValueType::Unknown;
}

bool GraphModel::opIsUnary(const QString& op)
{
    return GraphTransformConfigParser::opIsUnary(op);
}

bool GraphModel::visualisationIsValid(const QString& visualisation) const
{
    VisualisationConfigParser p;
    const bool parsed = p.parse(visualisation, "warnOnFailure"_no);

    if(parsed)
    {
        const auto& visualisationConfig = p.result();

        if(_->_application->visualisationChannelFactory(visualisationConfig._channelName) == nullptr)
            return false;

        return true;
    }

    return false;
}

void GraphModel::buildVisualisations(const QStringList& visualisations)
{
    SCOPE_TIMER_MULTISAMPLES(50)

    _->_visualisationRebuildRequired = false;

    _->_mappedNodeVisuals.resetElements();
    _->_mappedEdgeVisuals.resetElements();
    _->_newTextVisuals.clear();
    clearVisualisationInfos();

    _->_visualisedAttributeNames.clear();
    _->_hasValidEdgeTextVisualisation = false;

    VisualisationsBuilder<NodeId> nodeVisualisationsBuilder(graph(), _->_mappedNodeVisuals);
    VisualisationsBuilder<EdgeId> edgeVisualisationsBuilder(graph(), _->_mappedEdgeVisuals);

    for(int index = 0; index < visualisations.size(); index++)
    {
        const auto& visualisation = visualisations.at(index);

        VisualisationConfigParser visualisationConfigParser;

        if(!visualisationConfigParser.parse(visualisation))
            continue;

        const auto& visualisationConfig = visualisationConfigParser.result();

        if(visualisationConfig.isFlagSet(u"disabled"_s))
            continue;

        const auto& attributeName = visualisationConfig._attributeName;
        const auto& channelName = visualisationConfig._channelName;
        auto& info = _->_visualisationInfos[index];

        // Track referenced attribute names, even if the attributes in question don't exist
        _->_visualisedAttributeNames.append(attributeName);

        if(!attributeExists(attributeName))
        {
            info.addAlert(AlertType::Error, tr("Attribute '%1' doesn't exist").arg(attributeName));
            continue;
        }

        const auto* factory = _->_application->visualisationChannelFactory(channelName);

        if(factory == nullptr)
        {
            info.addAlert(AlertType::Error, tr("Visualisation channel '%1' doesn't exist").arg(channelName));
            continue;
        }

        const auto attribute = attributeValueByName(attributeName);

        factory->findErrors(attribute.elementType(), info);

        if(!factory->supports(attribute.valueType()))
        {
            info.addAlert(AlertType::Error, tr("Visualisation doesn't support attribute type"));
            continue;
        }

        auto channel = factory->create(visualisationConfig);

        if(attribute.elementType() == ElementType::Edge && channelName == u"Text"_s)
            _->_hasValidEdgeTextVisualisation = true;

        if(attribute.valueType() == ValueType::String)
        {
            auto sharedValues = attribute.sharedValues();
            if(sharedValues.empty())
            {
                if(attribute.elementType() == ElementType::Node)
                    sharedValues = attribute.findSharedValuesForElements(graph().nodeIds());
                else if(attribute.elementType() == ElementType::Edge)
                    sharedValues = attribute.findSharedValuesForElements(graph().edgeIds());
            }

            if(!visualisationConfig.isFlagSet(u"assignByQuantity"_s))
            {
                // Sort in natural order so that e.g. "Thing 1" is always
                // assigned a visualisation before "Thing 2"
                std::ranges::sort(sharedValues,
                [](const auto& a, const auto& b)
                {
                    return u::numericCompare(a._value, b._value) < 0;
                });
            }
            else
            {
                // Shared values should already be sorted at this point,
                // but resort anyway as in that case it'll be cheap and
                // if it's not sorted (for whatever reason), we need it
                // to be sorted
                std::ranges::sort(sharedValues,
                [](const auto& a, const auto& b)
                {
                    if(a._count == b._count)
                        return u::numericCompare(a._value, b._value) < 0;

                    return a._count > b._count;
                });
            }

            for(const auto& sharedValue : sharedValues)
            {
                channel->addValue(sharedValue._value);
                info.addStringValue(sharedValue._value);
            }
        }

        switch(attribute.elementType())
        {
        case ElementType::Node:
            nodeVisualisationsBuilder.build(attribute, *factory, *channel, visualisationConfig, index, info);
            break;

        case ElementType::Edge:
            edgeVisualisationsBuilder.build(attribute, *factory, *channel, visualisationConfig, index, info);
            break;

        default:
            break;
        }

        const auto textVisuals = channel->textVisuals(attributeName, *this, _->_transformedGraph);

        for(const auto& [componentId, textVisual] : textVisuals)
        {
            auto& existingTextVisuals = _->_newTextVisuals[componentId];
            existingTextVisuals.insert(existingTextVisuals.end(), textVisual.begin(), textVisual.end());
        }
    }

    nodeVisualisationsBuilder.findOverrideAlerts(_->_visualisationInfos);
    edgeVisualisationsBuilder.findOverrideAlerts(_->_visualisationInfos);

    _->requestFullVisualUpdate();
    scheduleVisualUpdate();
}

bool GraphModel::transformRebuildRequired() const { return _->_transformRebuildRequired; }
bool GraphModel::visualisationRebuildRequired() const { return _->_visualisationRebuildRequired; }

bool GraphModel::hasValidEdgeTextVisualisation() const
{
    return _->_hasValidEdgeTextVisualisation;
}

QStringList GraphModel::availableVisualisationChannelNames(ElementType elementType, ValueType valueType) const
{
    QStringList stringList;

    for(const auto& [channelName, factory] : _->_application->visualisationChannelFactories())
    {
        if(factory->appliesTo(elementType) && factory->supports(valueType))
            stringList.append(channelName);
    }

    return stringList;
}

bool GraphModel::visualisationChannelAllowsMapping(const QString& channelName) const
{
    if(channelName.isEmpty())
        return false;

    const auto* factory = _->_application->visualisationChannelFactory(channelName);

    if(factory == nullptr)
        return false;

    return factory->allowsMapping();
}

QStringList GraphModel::visualisationDescription(const QString& attributeName, const QStringList& channelNames) const
{
    QStringList descriptions;

    if(!attributeExists(attributeName))
        return descriptions;

    for(const auto& channelName : channelNames)
    {
        const auto* factory = _->_application->visualisationChannelFactory(channelName);

        if(factory == nullptr)
            return descriptions;

        const auto attribute = attributeValueByName(attributeName);

        if(!factory->supports(attribute.valueType()))
            descriptions.append(tr("This visualisation channel is not supported for the attribute type."));
        else
            descriptions.append(factory->description(attribute.elementType(), attribute.valueType()));
    }

    return descriptions;
}

void GraphModel::clearVisualisationInfos()
{
    _->_visualisationInfos.clear();
}

bool GraphModel::hasVisualisationInfo() const
{
    return !_->_visualisationInfos.empty();
}

const VisualisationInfo& GraphModel::visualisationInfoAtIndex(int index) const
{
    static const VisualisationInfo nullVisualisationInfo;

    if(_->_visualisationInfos.contains(index))
        return _->_visualisationInfos.at(index);

    return nullVisualisationInfo;
}

QVariantMap GraphModel::visualisationDefaultParameters(ValueType valueType, const QString& channelName) const
{
    const auto* factory = _->_application->visualisationChannelFactory(channelName);

    if(factory == nullptr)
        return {};

    return factory->defaultParameters(valueType);
}

std::vector<QString> GraphModel::attributeNames(ElementType elementType) const
{
    std::vector<QString> attributeNames;

    for(const auto& attribute : _->_attributes)
    {
        if(Flags<ElementType>(elementType).test(attribute.second.elementType()))
            attributeNames.emplace_back(attribute.first);
    }

    return attributeNames;
}

Attribute& GraphModel::createAttribute(const AttributeDeclaration& declaration)
{
    return GraphModel::createAttribute(declaration._name)
        .setDisplayName(declaration._displayName)
        .setDisplayValueFns(declaration._displayValueFns);
}

Attribute& GraphModel::createAttribute(QString name, QString* assignedName, QString clashHint)
{
    const QString requestedName = name;
    name = normalisedAttributeName(name, clashHint);

    if(assignedName != nullptr)
        *assignedName = name;

    Attribute& attribute = _->_attributes[name];

    // If we're creating an attribute during the graph transform, it's
    // a dynamically created attribute rather than a persistent one,
    // so mark it as such
    if(_graphTransformsAreChanging)
        attribute.setFlag(AttributeFlag::Dynamic);

    for(auto* tracker : _->_attributeChangesTrackers)
    {
        tracker->assignName(requestedName, name);

        if(_graphTransformsAreChanging && _->_removedDynamicAttributeNames.contains(name))
            tracker->change(name);
        else
            tracker->add(name);
    }

    return attribute;
}

void GraphModel::addAttributes(const std::map<QString, Attribute>& attributes)
{
    _->_attributes.insert(attributes.begin(), attributes.end());
}

void GraphModel::removeAttribute(const QString& name)
{
    if(!_->_attributes.contains(name))
        return;

    _->_attributes.erase(name);

    for(auto* tracker : _->_attributeChangesTrackers)
        tracker->remove(name);
}

const Attribute* GraphModel::attributeByName(const QString& name) const
{
    const auto attributeName = Attribute::parseAttributeName(name);

    if(!_->_attributes.contains(attributeName._name))
    {
        qDebug() << "WARNING: attribute unknown in attributeByName" << attributeName._name;
        return nullptr;
    }

    return &_->_attributes.at(attributeName._name);
}

Attribute* GraphModel::attributeByName(const QString& name)
{
    return const_cast<Attribute*>(const_cast<const GraphModel*>(this)->attributeByName(name));
}

bool GraphModel::attributeExists(const QString& name) const
{
    const auto attributeName = Attribute::parseAttributeName(name);
    return _->_attributes.contains(attributeName._name);
}

QString GraphModel::attributeDisplayValue(const QString& name, const QString& value) const
{
    if(!attributeExists(name))
        return value;

    const auto* attribute = attributeByName(name);
    return attribute != nullptr ? attribute->displayValue(value) : value;
}

QString GraphModel::attributeStoredValue(const QString& name, const QString& displayValue) const
{
    if(!attributeExists(name))
        return displayValue;

    const auto* attribute = attributeByName(name);
    return attribute != nullptr ? attribute->storedValue(displayValue) : displayValue;
}

const AttributeDeclaration* GraphModel::attributeDeclaration(const QString& name) const
{
    return _->_application->attributeDeclaration(name, _plugin);
}

bool GraphModel::attributeIsDeclared(const QString& name) const
{
    return attributeDeclaration(name) != nullptr;
}

QString GraphModel::attributeDisplayName(const QString& name) const
{
    if(name.isEmpty())
        return {};

    const auto displayNameOf = [this](const QString& attributeName)
    {
        const auto* attribute = _->_attributes.contains(attributeName) ?
            &_->_attributes.at(attributeName) : nullptr;

        if(attribute != nullptr && !attribute->displayName().isEmpty())
            return attribute->displayName();

        const auto* declaredAttribute = attributeDeclaration(attributeName);
        if(declaredAttribute != nullptr && !declaredAttribute->_displayName.isEmpty())
            return declaredAttribute->_displayName;

        if(attribute != nullptr)
            return attributeName;

        // It doesn't exist, so there's no name to show for it
        return QObject::tr("Unknown Attribute");
    };

    if(_->_attributes.contains(name))
        return displayNameOf(name);

    return Attribute::fullyQualifiedDisplayName(name, displayNameOf);
}

bool GraphModel::attributeIsValid(const QString& name) const
{
    if(!attributeExists(name))
        return false;

    const auto attributeName = Attribute::parseAttributeName(name);
    const auto* attribute = &_->_attributes.at(attributeName._name);

    const bool attributeDisabled = _graphTransformsAreChanging &&
        attribute->testFlag(AttributeFlag::DisableDuringTransform);

    return !attributeDisabled;
}

Attribute GraphModel::attributeValueByName(const QString& name) const
{
    const auto attributeName = Attribute::parseAttributeName(name);

    if(!_->_attributes.contains(attributeName._name))
    {
        qDebug() << "WARNING: attribute unknown in attributeValueByName" << attributeName._name;
        return {};
    }

    auto attribute = _->_attributes.at(attributeName._name);

    if(!attributeName._parameter.isEmpty())
        attribute.setParameterValue(attributeName._parameter);

    if(attributeName._type != Attribute::EdgeNodeType::None)
    {
        return Attribute::edgeNodesAttribute(_->_graph,
            attribute, attributeName._type);
    }

    return attribute;
}

void GraphModel::calculateAttributeRange(const IGraph* graph, Attribute& attribute)
{
    if(!attribute.testFlag(AttributeFlag::AutoRange))
        return;

    if(attribute.elementType() == ElementType::Node)
        attribute.autoSetRangeForElements(graph->nodeIds());
    else if(attribute.elementType() == ElementType::Edge)
        attribute.autoSetRangeForElements(graph->edgeIds());
    else if(attribute.elementType() == ElementType::Component)
        qDebug() << "calculateAttributeRange called on component attribute";
}

void GraphModel::calculateAttributeRange(Attribute& attribute)
{
    calculateAttributeRange(&mutableGraph(), attribute);
}

static void calculateAttributeRanges(const Graph* graph,
    std::map<QString, Attribute>& attributes)
{
    for(auto& attribute : make_value_wrapper(attributes)) // clazy:exclude=compare-member-check
        GraphModel::calculateAttributeRange(graph, attribute);
}

void GraphModel::initialiseAttributeRanges()
{
    calculateAttributeRanges(&mutableGraph(), _->_attributes);
}

void GraphModel::initialiseSharedAttributeValues()
{
    for(auto& attribute : make_value_wrapper(_->_attributes)) // clazy:exclude=compare-member-check
        _->updateSharedAttributeValues(attribute);
}

bool GraphModel::attributeNameIsValid(const QString& attributeName)
{
    if(attributeName.isEmpty())
        return false;

    const auto attributeNameRegex = QRegularExpression(IAttribute::ValidNameRegex);
    return attributeNameRegex.match(attributeName).hasMatch();
}

UserNodeData& GraphModel::userNodeData() { return _->_userNodeData; }
UserEdgeData& GraphModel::userEdgeData() { return _->_userEdgeData; }

void GraphModel::clearHighlightedNodes()
{
    highlightNodes({});
}

void GraphModel::highlightNodes(const NodeIdSet& nodeIds)
{
    bool requested = false;

    _->requestVisualUpdate([this, &nodeIds, &requested](auto& pending)
    {
        const auto& latestHighlightedNodeIds = pending._highlightedNodeIds ?
            *pending._highlightedNodeIds : _->_highlightedNodeIds;

        if(latestHighlightedNodeIds.empty() && nodeIds.empty())
            return;

        pending._highlightedNodeIds = nodeIds;
        pending._full = true;
        requested = true;
    });

    if(requested)
        scheduleVisualUpdate();
}

void GraphModel::enableVisualUpdates()
{
    // Loading has only just built the transforms and visualisations from scratch
    _->_transformRebuildRequired = false;
    _->_visualisationRebuildRequired = false;

    _visualUpdatesEnabled = true;
    _->requestFullVisualUpdate();

    // This is the one update made on the main thread, and it is made here deliberately.
    // Loading has finished, so there is no command to overlap, and the renderer is only
    // ever created while the main thread is blocked, so it cannot appear part way through
    // this update, and then read the visuals while they are being written, or see the
    // end of the change without having seen its beginning
    applyPendingVisualUpdates();
}

static float mappedSize(float min, float max, float user, float mapped = -1.0f)
{
    if(mapped < 0.0f)
        return user;

    // The fraction of the mapped value that contributes to the final value
    const float mappedRange = 0.75f;

    const auto normalised = u::normalise(min, max, user);
    const auto out = (mapped * mappedRange) + (normalised * (1.0f - mappedRange));

    return min + (out * (max - min));
}

static float mappedTextSize(float user, float mapped = -1.0f)
{
    const auto value = mapped >= 0.0f ?
        ((1.0f * user) + (2.0f * mapped)) / 3.0f :
        user;

    return value < 0.5f ?
        u::interpolate(LimitConstants::minimumTextSize(), 1.0f, value / 0.5f) :
        u::interpolate(1.0f, LimitConstants::maximumTextSize(), (value - 0.5f) / 0.5f);
}

bool GraphModel::nodeIsUnhighlighted(NodeId nodeId, bool nodeIsSelected) const
{
    const auto isNotFound = !_->_foundNodeIds.empty() && !_->_foundNodeIds.contains(nodeId);
    const auto isNotHighlighted = !_->_highlightedNodeIds.empty() && nodeIsSelected &&
        !_->_highlightedNodeIds.contains(nodeId);

    return (isNotFound && _->_nodesMaskActive) || isNotHighlighted;
}

void GraphModel::scheduleVisualUpdate()
{
    // Before visual updates are enabled requests only accumulate, and
    // enabling them schedules the update that takes account of them all
    if(_visualUpdatesEnabled)
        emit visualUpdateRequested();
}

void GraphModel::applyPendingVisualUpdates()
{
    if(!_visualUpdatesEnabled)
        return;

    // Nothing locks the graph while it is read here: after loading it only ever changes
    // in commands, and this only ever runs between them, or at the end of one

    GraphModelImpl::PendingVisualUpdate pending;
    NodeIdSet previousSelectedNodeIds;
    bool maskChanged = false;

    {
        const std::unique_lock<std::mutex> pendingLock(_->_pendingVisualUpdateMutex);
        pending = std::exchange(_->_pendingVisualUpdate, {});

        if(pending._selectedNodeIds)
        {
            previousSelectedNodeIds = std::exchange(_->_selectedNodeIds,
                std::move(*pending._selectedNodeIds));
        }

        if(pending._nodesMaskActive)
        {
            maskChanged = std::exchange(_->_nodesMaskActive,
                *pending._nodesMaskActive) != *pending._nodesMaskActive;
        }

        if(pending._foundNodeIds)
            _->_foundNodeIds = std::move(*pending._foundNodeIds);

        if(pending._highlightedNodeIds)
            _->_highlightedNodeIds = std::move(*pending._highlightedNodeIds);
    }

    // Whether a mask is in place affects the highlight state of every node, not
    // just the ones whose selected state changed, so there is no shortcut here
    if(pending._full || maskChanged)
        updateVisuals(pending._force);
    else if(pending._selectedNodeIds)
        updateSelectionVisuals(previousSelectedNodeIds);
}

static Flags<VisualChangeFlags> stateChangesBetween(const Flags<VisualFlags>& previous, const Flags<VisualFlags>& current)
{
    Flags<VisualChangeFlags> changes;

    if(previous.test(VisualFlags::Selected) != current.test(VisualFlags::Selected))
        changes.set(VisualChangeFlags::Selection);

    if(previous.test(VisualFlags::Unhighlighted) != current.test(VisualFlags::Unhighlighted))
        changes.set(VisualChangeFlags::Unhighlight);

    return changes;
}

void GraphModel::updateVisuals(bool force)
{
    std::unique_lock<std::shared_mutex> visualsLock(_->_visualsMutex);

    const float userNodeSize = _->_nodeSize;
    const float userEdgeSize = _->_edgeSize;
    const float userTextSize = _->_textSize;

    const auto nodeColor      = ElementVisual::colorFrom(u::pref(u"visuals/defaultNodeColor"_s).value<QColor>());
    const auto edgeColor      = ElementVisual::colorFrom(u::pref(u"visuals/defaultEdgeColor"_s).value<QColor>());
    auto multiColor     = ElementVisual::colorFrom(u::pref(u"visuals/multiElementColor"_s).value<QColor>());
    const auto nodeSize       = u::interpolate(LimitConstants::minimumNodeSize(), LimitConstants::maximumNodeSize(), userNodeSize);
    const auto edgeSize       = u::interpolate(LimitConstants::minimumEdgeSize(), LimitConstants::maximumEdgeSize(), userEdgeSize);
    const auto textSize       = mappedTextSize(userTextSize);
    auto textColor      = ElementVisual::colorFrom(Document::contrastingColorForBackground());
    auto meIndicators   = u::pref(u"visuals/showMultiElementIndicators"_s).toBool();

    auto& nodeVisuals = _->_nodeVisuals;
    auto& edgeVisuals = _->_edgeVisuals;

    Flags<VisualChangeFlags> nodeChanges;
    Flags<VisualChangeFlags> edgeChanges;

    bool changing = false;
    auto beginChanging = [this, &changing]
    {
        if(changing)
            return;

        changing = true;
        emit visualsWillChange();
    };

    auto setIfChanged = [&beginChanging](auto& destination, const auto& value,
        Flags<VisualChangeFlags>& changes, VisualChangeFlags change)
    {
        if(destination != value) // clazy:exclude=compare-member-check
        {
            beginChanging();
            destination = value;
            changes.set(change);
        }
    };

    const auto setStateIfChanged = [&beginChanging](Flags<VisualFlags>& destination, const Flags<VisualFlags>& state,
        Flags<VisualChangeFlags>& changes)
    {
        const auto change = stateChangesBetween(destination, state);

        if(*change == VisualChangeFlags::None)
            return;

        beginChanging();
        destination = state;
        changes.set(*change);
    };

    if(force)
        beginChanging();

    // An edge's state is accumulated from the nodes it joins, so it is staged here and
    // written back once complete, rather than being cleared and rebuilt where it lives
    EdgeArray<Flags<VisualFlags>> newEdgeStates(graph());

    for(const auto edgeId : graph().edgeIds())
    {
        newEdgeStates[edgeId] = edgeVisuals[edgeId]._state;
        newEdgeStates[edgeId].reset(VisualFlags::Selected, VisualFlags::Unhighlighted);
    }

    const auto setElementVisual = [&](auto elementId, auto& visual, const auto& mapped,
        float size, const ElementVisual::Color& color, const QString& text,
        Flags<VisualChangeFlags>& changes)
    {
        setIfChanged(visual._size, size, changes, VisualChangeFlags::Size);

        setIfChanged(visual._outerColor, ElementVisual::isSet(mapped._outerColor) ?
            mapped._outerColor : color, changes, VisualChangeFlags::Color);

        setIfChanged(visual._innerColor,
            !meIndicators || graph().typeOf(elementId) == MultiElementType::Not ?
            visual._outerColor : multiColor, changes, VisualChangeFlags::Color);

        setIfChanged(visual._text, !mapped._text.isEmpty() ?
            mapped._text : text, changes, VisualChangeFlags::Text);

        setIfChanged(visual._textSize, mappedTextSize(userTextSize, mapped._textSize),
            changes, VisualChangeFlags::TextSize);

        setIfChanged(visual._textColor, ElementVisual::isSet(mapped._textColor) ?
            mapped._textColor : textColor, changes, VisualChangeFlags::TextColor);
    };

    for(const auto nodeId : graph().nodeIds())
    {
        auto& visual = nodeVisuals[nodeId];
        const auto& mapped = _->_mappedNodeVisuals[nodeId];

        setElementVisual(nodeId, visual, mapped,
            mappedSize(LimitConstants::minimumNodeSize(), LimitConstants::maximumNodeSize(),
            nodeSize, mapped._size), nodeColor, nodeName(nodeId), nodeChanges);

        const auto nodeIsSelected = _->_selectedNodeIds.contains(nodeId);
        const auto nodeUnhighlighted = nodeIsUnhighlighted(nodeId, nodeIsSelected);

        auto state = visual._state;
        state.setState(VisualFlags::Selected, nodeIsSelected);
        state.setState(VisualFlags::Unhighlighted, nodeUnhighlighted);
        setStateIfChanged(visual._state, state, nodeChanges);

        if(nodeIsSelected)
        {
            for(const auto edgeId : graph().edgeIdsForNodeId(nodeId))
                newEdgeStates[edgeId].set(VisualFlags::Selected);
        }

        if(nodeUnhighlighted)
        {
            for(const auto edgeId : graph().edgeIdsForNodeId(nodeId))
                newEdgeStates[edgeId].set(VisualFlags::Unhighlighted);
        }
    }

    for(const auto edgeId : graph().edgeIds())
    {
        auto& visual = edgeVisuals[edgeId];
        const auto& mapped = _->_mappedEdgeVisuals[edgeId];

        // An edge is never drawn thicker than either of the nodes it joins
        const auto& edge = graph().edgeById(edgeId);
        const auto size = std::min({mappedSize(LimitConstants::minimumEdgeSize(),
            LimitConstants::maximumEdgeSize(), edgeSize, mapped._size),
            nodeVisuals[edge.sourceId()]._size, nodeVisuals[edge.targetId()]._size});

        setElementVisual(edgeId, visual, mapped, size, edgeColor, {}, edgeChanges);

        setStateIfChanged(visual._state, newEdgeStates[edgeId], edgeChanges);
    }

    for(auto& [componentId, textVisuals] : _->_newTextVisuals)
    {
        for(auto& textVisual : textVisuals)
        {
            // This is a reasonable approximation for fixing the text size to something that
            // is close to the average radius of the node island being annotated
            textVisual._size = textSize * std::cbrt(static_cast<float>(textVisual._nodeIds.size()));
            textVisual._color = textColor;
        }
    }

    const auto findTextVisualsChange = [](const TextVisuals& previous, const TextVisuals& current)
    {
        Flags<VisualChangeFlags> change;

        if(previous.size() != current.size())
            return VisualChangeFlags::Text;

        const auto previousComponentIds = u::keysFor(previous);
        const auto currentComponentIds = u::keysFor(current);

        if(previousComponentIds != currentComponentIds)
            return VisualChangeFlags::Text;

        for(const ComponentId componentId : previousComponentIds)
        {
            const auto& previousTextVisuals = previous.at(componentId);
            const auto& currentTextVisuals = current.at(componentId);

            if(previousTextVisuals.size() != currentTextVisuals.size())
                return VisualChangeFlags::Text;

            for(size_t i = 0; i < previousTextVisuals.size(); i++)
            {
                const auto& previousTextVisual = previousTextVisuals.at(i);
                const auto& currentTextVisual = currentTextVisuals.at(i);

                if(previousTextVisual._nodeIds != currentTextVisual._nodeIds)
                    return VisualChangeFlags::Text;

                if(previousTextVisual._color != currentTextVisual._color)
                    change.set(VisualChangeFlags::TextColor);

                if(previousTextVisual._size != currentTextVisual._size)
                    change.set(VisualChangeFlags::TextSize);
            }
        }

        return *change;
    };

    const VisualChangeFlags textChange = findTextVisualsChange(_->_textVisuals, _->_newTextVisuals);

    if(textChange != VisualChangeFlags::None)
        beginChanging();

    if(!changing)
        return;

    {
        const std::unique_lock<std::mutex> textVisualsLock(_->_textVisualsMutex);

        _->_textVisuals = _->_newTextVisuals;
        updateTextVisualPositions(_->_textVisuals, _->_nodePositions);
    }

    visualsLock.unlock();
    emit visualsChanged(*nodeChanges, *edgeChanges, textChange);
}

// When the selection changes, only update the selection visuals
void GraphModel::updateSelectionVisuals(const NodeIdSet& previousSelectedNodeIds)
{
    std::vector<NodeId> changedNodeIds;
    std::ranges::set_symmetric_difference(_->_selectedNodeIds, previousSelectedNodeIds,
        std::back_inserter(changedNodeIds));

    if(changedNodeIds.empty())
        return;

    std::unique_lock<std::shared_mutex> visualsLock(_->_visualsMutex);

    emit visualsWillChange();

    Flags<VisualChangeFlags> nodeChange;
    Flags<VisualChangeFlags> edgeChange;

    for(const auto nodeId : changedNodeIds)
    {
        auto& nodeVisual = _->_nodeVisuals[nodeId];
        const auto previousState = nodeVisual._state;

        const auto nodeIsSelected = _->_selectedNodeIds.contains(nodeId);

        nodeVisual._state.setState(VisualFlags::Selected, nodeIsSelected);
        nodeVisual._state.setState(VisualFlags::Unhighlighted,
            nodeIsUnhighlighted(nodeId, nodeIsSelected));

        nodeChange.set(*stateChangesBetween(previousState, nodeVisual._state));
    }

    for(const auto nodeId : changedNodeIds)
    {
        for(const auto edgeId : graph().edgeIdsForNodeId(nodeId))
        {
            auto& edgeVisual = _->_edgeVisuals[edgeId];
            const auto previousState = edgeVisual._state;

            // An edge is selected or unhighlighted if either of the nodes it joins is;
            // those are precisely the nodes whose edgeIdsForNodeId contains it
            const auto& edge = graph().edgeById(edgeId);
            const auto sourceState = _->_nodeVisuals[edge.sourceId()]._state;
            const auto targetState = _->_nodeVisuals[edge.targetId()]._state;

            edgeVisual._state.setState(VisualFlags::Selected,
                sourceState.test(VisualFlags::Selected) ||
                targetState.test(VisualFlags::Selected));

            edgeVisual._state.setState(VisualFlags::Unhighlighted,
                sourceState.test(VisualFlags::Unhighlighted) ||
                targetState.test(VisualFlags::Unhighlighted));

            edgeChange.set(*stateChangesBetween(previousState, edgeVisual._state));
        }
    }

    visualsLock.unlock();
    emit visualsChanged(*nodeChange, *edgeChange, VisualChangeFlags::None);
}

void GraphModel::onSelectionChanged(const SelectionManager* selectionManager)
{
    auto selectedNodeIds = selectionManager->selectedNodes();
    auto nodesMaskActive = selectionManager->nodesMaskActive();

    _->requestVisualUpdate([&selectedNodeIds, nodesMaskActive](auto& pending)
    {
        pending._selectedNodeIds = std::move(selectedNodeIds);
        pending._nodesMaskActive = nodesMaskActive;
    });

    scheduleVisualUpdate();
}

void GraphModel::onFoundNodeIdsChanged(const SearchManager* searchManager)
{
    auto foundNodeIds = searchManager->foundNodeIds();

    _->requestVisualUpdate([&foundNodeIds](auto& pending)
    {
        pending._foundNodeIds = std::move(foundNodeIds);
        pending._full = true;
    });

    scheduleVisualUpdate();
}

void GraphModel::onPreferenceChanged(const QString& name, const QVariant&)
{
    if(!name.startsWith(u"visuals"_s))
        return;

    const bool force = name.endsWith(u"backgroundColor"_s) ||
        name.endsWith(u"showNodeText"_s) ||
        name.endsWith(u"showEdgeText"_s) ||
        name.endsWith(u"showEdges"_s) ||
        name.endsWith(u"showLoopEdges"_s) ||
        name.endsWith(u"edgeVisualType"_s) ||
        name.endsWith(u"highlightColor"_s) ||
        name.endsWith(u"textFont"_s) ||
        name.endsWith(u"textSize"_s) ||
        name.endsWith(u"textAlignment"_s) ||
        name.endsWith(u"showIllegibleText"_s);

    _->requestVisualUpdate([force](auto& pending)
    {
        pending._full = true;
        pending._force = pending._force || force;
    });

    scheduleVisualUpdate();
}

void GraphModel::onLayoutChanged()
{
    // This occurs on the layout thread
    const std::unique_lock<std::mutex> lock(_->_textVisualsMutex);
    updateTextVisualPositions(_->_textVisuals, _->_nodePositions);
}

void GraphModel::onMutableGraphChanged(const Graph* graph)
{
    calculateAttributeRanges(graph, _->_attributes);
}

void GraphModel::onTransformedGraphWillChange(const Graph*)
{
    // The graph may gain elements that have never been through a full visual
    // update, so whatever next asks for an update must get a full one
    _->requestFullVisualUpdate();

    // Rebuilding applies the transforms to the attribute values as they now are
    _->_transformRebuildRequired = false;

    // Store previous attributes for comparison
    _->_previousAttributeIdentities = _->currentAttributeIdentities();

    removeDynamicAttributes();

    _graphTransformsAreChanging = true;
}

void GraphModel::onTransformedGraphChanged(const Graph*, bool changeOccurred)
{
    _->_removedDynamicAttributeNames.clear();

    const auto attributeIdentities = _->currentAttributeIdentities();

    // Compare with previous attributes
    auto removedAttributeIdentities = u::setDifference(_->_previousAttributeIdentities, attributeIdentities);
    auto addedAttributeIdentities = u::setDifference(attributeIdentities, _->_previousAttributeIdentities);

    QStringList removedAttributeNames;
    QStringList addedAttributeNames;

    const auto identityToName = [](const auto& identity) { return identity._name; };

    std::ranges::transform(removedAttributeIdentities,
        std::back_inserter(removedAttributeNames), identityToName);
    std::ranges::transform(addedAttributeIdentities,
        std::back_inserter(addedAttributeNames), identityToName);

    QStringList changedAttributeNames(std::move(_->_changedDynamicAttributeNames));

    changedAttributeNames.erase(std::ranges::remove_if(changedAttributeNames,
    [&removedAttributeNames, &addedAttributeNames](const auto& dynamicAttributeName)
    {
        return removedAttributeNames.contains(dynamicAttributeName) ||
            addedAttributeNames.contains(dynamicAttributeName);
    }).begin(), changedAttributeNames.end());

    // When the graph changes, every attribute's range and shared values also potentially change
    for(auto& [name, attribute] : _->_attributes)
    {
        // These ones will be taken care of in onAttributesChanged, below...
        if(addedAttributeNames.contains(name) || changedAttributeNames.contains(name))
            continue;

        calculateAttributeRange(attribute);
        _->updateSharedAttributeValues(attribute);
    }

    emit attributesChanged(addedAttributeNames, removedAttributeNames,
        changedAttributeNames, changeOccurred);

    _graphTransformsAreChanging = false;
}

// This will also be called when the transformed graph changes, even if there are no actual attribute changes
void GraphModel::onAttributesChanged(const QStringList& addedNames, const QStringList& removedNames,
    const QStringList& changedValuesNames, bool graphChangeOccurred)
{
    for(const auto& attributeName : u::combine(addedNames, changedValuesNames))
    {
        auto& attribute = _->_attributes.at(Attribute::parseAttributeName(attributeName)._name);

        if(attribute.testFlag(AttributeFlag::Dynamic) && attribute.userDefined())
        {
            qDebug() << "WARNING: Dynamic attribute" << attributeName <<
                "has userDefined set, this is not allowed, resetting...";
            attribute.setUserDefined(false);
        }

        calculateAttributeRange(attribute);
        _->updateSharedAttributeValues(attribute);
    }

    // Attribute changes may require a graph transform or visualisation to be rebuilt
    QStringList changed;
    changed << addedNames << removedNames << changedValuesNames;
    u::removeDuplicates(changed);

    const bool transformRebuildRequired = !_graphTransformsAreChanging &&
        _->_transformedGraph.onAttributeValuesChangedExternally(changed);

    const bool visualisationRebuildRequired = graphChangeOccurred || !u::setIntersection(
        static_cast<const QList<QString>&>(_->_visualisedAttributeNames),
        static_cast<const QList<QString>&>(changed)).empty();

    if(transformRebuildRequired)
        _->_transformRebuildRequired = true;

    if(visualisationRebuildRequired)
        _->_visualisationRebuildRequired = true;

    // The rebuilds happen alongside the next visual update
    if(transformRebuildRequired || visualisationRebuildRequired)
        scheduleVisualUpdate();
}

AttributeChangesTracker::AttributeChangesTracker(GraphModel* graphModel,
    NamedBool<"emitOnDestruct"> emitOnDestruct) :
    _graphModel(graphModel), _emitOnDestruct(emitOnDestruct)
{
    _graphModel->_->_attributeChangesTrackers.insert(this);
}

AttributeChangesTracker::~AttributeChangesTracker()
{
    if(_emitOnDestruct)
        emitAttributesChanged();

    _graphModel->_->_attributeChangesTrackers.erase(this);
}

void AttributeChangesTracker::assignName(const QString& requestedName, const QString& assignedName)
{
    _assignedNames[requestedName] = assignedName;
}

void AttributeChangesTracker::add(const QString& name)
{
    if(_changed.contains(name))
    {
        qDebug() << "AttributeChangesTracker::add called on attribute marked as changed" << name;
        _changed.remove(name);
    }

    if(_removed.contains(name))
    {
        // If it's been removed and added, count that as changed (potentially)
        _removed.remove(name);
        _changed.insert(name);
    }
    else
       _added.insert(name);
}

void AttributeChangesTracker::remove(const QString& name)
{
    if(_added.contains(name))
    {
        // If it's been added and removed, count that as net zero
        _added.remove(name);
    }
    else
        _removed.insert(name);
}

void AttributeChangesTracker::change(const QString& name)
{
    // Only count an attribute as changed if it's not new
    if(!_added.contains(name))
        _changed.insert(name);
}

QStringList AttributeChangesTracker::addedOrChanged() const
{
    auto combined = u::combine(_added, _changed);
    return {combined.begin(), combined.end()};
}

void AttributeChangesTracker::emitAttributesChanged()
{
    if(_added.empty() && _removed.empty() && _changed.empty())
        return;

    emit _graphModel->attributesChanged(added(), removed(), changed(), false);
}
