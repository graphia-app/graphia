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

#ifndef CORRELATIONPLUGIN_H
#define CORRELATIONPLUGIN_H

#include "shared/plugins/baseplugin.h"
#include "shared/graph/igraphmodel.h"
#include "shared/graph/grapharray.h"
#include "shared/graph/edgelist.h"
#include "shared/loading/tabulardata.h"
#include "shared/loading/iparser.h"
#include "shared/loading/userdata.h"
#include "shared/loading/userelementdata.h"

#include "loading/correlationfileparser.h"

#include "columnannotation.h"
#include "correlationtype.h"
#include "correlationdatavector.h"
#include "correlationnodeattributetablemodel.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QList>
#include <QUrl>
#include <QVariant>
#include <QVariantMap>
#include <QColor>
#include <QRect>

#include <cstddef>
#include <memory>
#include <mutex>
#include <vector>
#include <map>

using namespace Qt::Literals::StringLiterals;

class CorrelationPluginInstance : public BasePluginInstance
{
    Q_OBJECT

    Q_PROPERTY(QAbstractTableModel* nodeAttributeTableModel READ nodeAttributeTableModel CONSTANT)

    Q_PROPERTY(QStringList columnAnnotationNames READ columnAnnotationNames NOTIFY columnAnnotationNamesChanged)

    Q_PROPERTY(QStringList sharedValuesAttributeNames READ sharedValuesAttributeNames
        NOTIFY sharedValuesAttributeNamesChanged)

    Q_PROPERTY(QStringList numericalAttributeNames READ numericalAttributeNames
        NOTIFY numericalAttributeNamesChanged)

    Q_PROPERTY(size_t numContinuousColumns MEMBER _numContinuousColumns NOTIFY numColumnsChanged)
    Q_PROPERTY(size_t numDiscreteColumns MEMBER _numDiscreteColumns NOTIFY numColumnsChanged)

public:
    CorrelationPluginInstance();

private:
    IGraphModel* _graphModel = nullptr;

    mutable std::mutex _nodeColorsMutex;
    std::vector<QColor> _nodeColors;

    size_t _numContinuousColumns = 0;
    size_t _numDiscreteColumns = 0;
    size_t _numRows = 0;

    std::vector<QString> _dataColumnNames;
    std::vector<ColumnAnnotation> _columnAnnotations;

    UserData _userColumnData;

    CorrelationNodeAttributeTableModel _nodeAttributeTableModel;

    std::vector<double> _continuousData;
    std::vector<QString> _discreteData;

    ContinuousDataVectors _continuousDataRows;
    DiscreteDataVectors _discreteDataRows;

    std::map<QString, size_t> _discreteDataValueIndex;

    double _continuousEpsilon = std::nextafter(0.0, 1.0);

    std::vector<size_t> _continuousHcOrder;

    std::unique_ptr<EdgeArray<double>> _correlationValues;
    double _minimumThreshold = 0.7;
    double _initialThreshold = 0.85;
    size_t _maximumK = 50;
    size_t _initialK = 25;
    bool _transpose = false;
    TabularData _tabularData;
    QRect _dataRect;
    CorrelationFilterType _correlationFilterType = CorrelationFilterType::Threshold;
    CorrelationDataType _correlationDataType = CorrelationDataType::Continuous;
    CorrelationType _continuousCorrelationType = CorrelationType::Pearson;
    CorrelationType _discreteCorrelationType = CorrelationType::Jaccard;
    CorrelationPolarity _correlationPolarity = CorrelationPolarity::Positive;
    ScalingType _scalingType = ScalingType::None;
    NormaliseType _normaliseType = NormaliseType::None;
    MissingDataType _missingDataType = MissingDataType::Constant;
    double _missingDataReplacementValue = 0.0;
    ClippingType _clippingType = ClippingType::None;
    double _clippingValue = 0.0;
    bool _treatAsBinary = false;
    QStringList _additionalTransforms;
    QStringList _additionalVisualisations;

    bool _valuesWereImputed = false;

    QString _correlationAttributeName;
    QString _correlationAbsAttributeName;

    // The rows that are selected in the table view
    QList<int> _highlightedRows;

    void initialise(const IPlugin* plugin, IDocument* document,
                    const IParserThread* parserThread) override;

    void setDataColumnName(size_t column, const QString& name);
    void makeDataColumnNamesUnique();

    void finishDataRow(size_t row);

    QAbstractTableModel* nodeAttributeTableModel() { return &_nodeAttributeTableModel; }
    void setNodeAttributeTableModelDataColumns();

    void buildDiscreteDataValueIndex(Progressable& progressable);

    const ContinuousDataVector& continuousDataRowForNodeId(NodeId nodeId) const;
    const DiscreteDataVector& discreteDataRowForNodeId(NodeId nodeId) const;

    QStringList sharedValuesAttributeNames() const;
    QStringList numericalAttributeNames() const;

public:
    Q_INVOKABLE void setHighlightedRows(const QList<int>& highlightedRows);

    void setDimensions(size_t numContinuousColumns, size_t numDiscreteColumns, size_t numRows);
    bool loadUserData(const TabularData& tabularData, const QRect& dataRect, IParser& parser);
    bool requiresNormalisation() const { return _normaliseType != NormaliseType::None; }
    bool normalise(IParser* parser);
    void finishDataRows();
    void createAttributes();

    EdgeList correlation(IParser& parser);

    bool transpose() const { return _transpose; }
    CorrelationDataType dataType() const { return _correlationDataType; }

    bool createEdges(const EdgeList& edges, IParser& parser);

    std::unique_ptr<IParser> parserForUrlTypeName(const QString& urlTypeName) override;
    void applyParameter(const QString& name, const QVariant& value) override;
    QStringList defaultTransforms() const override;
    QStringList defaultVisualisations() const override;

    size_t numColumns() const { return _numContinuousColumns + _numDiscreteColumns; }

    size_t numContinuousColumns() const { return _numContinuousColumns; }
    double continuousDataAt(size_t row, size_t column) const;
    double continuousEpsilon() const { return _continuousEpsilon; }

    size_t numDiscreteColumns() const { return _numDiscreteColumns; }
    QString discreteDataAt(size_t row, size_t column) const;

    int discreteDataValueIndex(const QString& value) const;

    QString rowName(size_t row) const;
    QString columnName(size_t column) const;
private:
    void copyNodeColors();
    QColor nodeColorForRowNoLocking(size_t row) const;

public:
    QColor nodeColorForRow(size_t row) const;
    QColor nodeColorForRows(const std::vector<size_t>& rows) const;

    UserData& userColumnData() { return _userColumnData; }
    void rebuildColumnAnnotations();
    QStringList columnAnnotationNames() const;
    const std::vector<ColumnAnnotation>& columnAnnotations() const { return _columnAnnotations; }
    const ColumnAnnotation* columnAnnotationByName(const QString& name) const;

    std::vector<size_t> rowsForGraph() const;
    QString attributeValueFor(const QString& attributeName, size_t row) const;

    Q_INVOKABLE void computeHierarchicalClustering();
    void setHcOrdering(const std::vector<size_t>& ordering);
    size_t hcColumn(size_t column) const;

    Q_INVOKABLE std::vector<int> rowsOfInterestByColumns(const std::vector<int>& columns,
        const std::vector<int>& rows, int percentile, double weight);

    QByteArray save(IMutableGraph& graph, Progressable& progressable) const override;
    bool load(const QByteArray& data, int dataVersion, IMutableGraph& graph, IParser& parser) override;

    QString log() const;

    Q_INVOKABLE void importAnnotationsFromTable(std::shared_ptr<TabularData> data,
        int keyRowIndex, const std::vector<int>& importRowIndices, bool replace);

private slots:
    void onLoadSuccess();
    void onSelectionChanged(const ISelectionManager* selectionManager);

signals:
    void columnAnnotationNamesChanged(const QStringList& added, const QStringList& removed);
    void columnAnnotationValuesChanged();
    void sharedValuesAttributeNamesChanged();
    void numericalAttributeNamesChanged();
    void highlightedRowsChanged();
    void numColumnsChanged();
    void hierarchicalClusteringComplete();
};

class CorrelationPlugin : public BasePlugin, public PluginInstanceProvider<CorrelationPluginInstance>
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID IPluginIID(Correlation) FILE "CorrelationPlugin.json")

public:
    void initialise(const IApplication* application) override;

    QString name() const override { return u"Correlation"_s; }
    QString displayName() const override { return tr("Correlation"); }
    QString description() const override
    {
        return tr("Creates a graph where nodes represent rows of data, "
                  "and edges represent correlations between said rows.");
    }

    QString imageSource() const override { return u"qrc:///qt/qml/Graphia/Plugins/Correlation/plots.svg"_s; }

    int dataVersion() const override { return 15; }

    QStringList identifyUrl(const QUrl& url) const override;
    QString failureReason(const QUrl& url) const override;

    bool editable() const override { return true; }
    bool directed() const override { return false; }

    QString parametersQmlType(const QString&) const override { return u"CorrelationParameters"_s; }
    QString qmlModule() const override { return u"Graphia.Plugins.Correlation"_s; }
    AttributeDeclarations attributeDeclarations() const override;

    Q_INVOKABLE QVariantMap correlationInfoFor(int correlationType) const;
};

Q_DECLARE_INTERFACE(CorrelationPlugin, IPluginIID(Correlation))

#endif // CORRELATIONPLUGIN_H
