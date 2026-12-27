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

#include "app/attributes/attribute.h"
#include "app/configgrammar.h"
#include "app/transform/graphtransformconfigparser.h"
#include "app/transform/transformdisplaytext.h"
#include "app/ui/qml/Graphia/availableattributesmodel.h"
#include "app/ui/qml/Graphia/enrichmenttablemodel.h"
#include "app/ui/visualisations/visualisationconfigparser.h"

#include "tests/common/documenttest.h"
#include "tests/common/testdocument.h"
#include "tests/common/testenvironment.h"
#include "tests/common/testgraphmodel.h"

#include "shared/loading/gmlfileparser.h"
#include "shared/plugins/nodeattributetablemodel.h"

#include <QtQuickTest/quicktest.h>
#include <QApplication>
#include <QByteArray>
#include <QQmlContext>
#include <QQmlEngine>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTranslator>
#include <QVariantMap>

#include <memory>
#include <utility>

using namespace Qt::Literals::StringLiterals;

namespace
{
// Translates the names of clusters, so they're displayed differently to how they're stored
class ClusterNameTranslator : public QTranslator
{
    Q_OBJECT

public:
    QString translate(const char*, const char* sourceText, const char*, int) const override
    {
        return qstrcmp(sourceText, "Cluster %1") == 0 ? u"Grappe %1"_s : QString{};
    }

    bool isEmpty() const override { return false; }
};

// Runs the QML tests in this directory, which test the JavaScript helpers the
// UI uses; anything they need from C++ that would otherwise come from a
// Document is provided here, as the context property "testHelper"
class Setup : public DocumentTest
{
    Q_OBJECT

    // A Document of two clusters, of three nodes and two, whose names are translated
    Q_PROPERTY(Document* clusteredDocument READ clusteredDocument CONSTANT)

    ClusterNameTranslator _clusterNameTranslator;

    // A graph with a few attributes, for availableAttributesModel
    std::unique_ptr<TestGraphModel> _graphModel;

    // A graph whose node attributes have names of very different lengths, for nodeAttributeTableModel
    std::unique_ptr<TestGraphModel> _tableGraphModel;
    std::unique_ptr<TestDocument> _tableDocument;

public:
    Setup() = default;

    Document* clusteredDocument() const { return _document.get(); }

    // As Document::parseGraphTransform
    Q_INVOKABLE QVariantMap parseGraphTransform(const QString& transform) const
    {
        GraphTransformConfigParser p;
        if(p.parse(transform))
            return p.result().asVariantMap(TestGraphModel::application()->transformFactory(p.result()._action));

        return {};
    }

    Q_INVOKABLE bool graphTransformIsValid(const QString& transform) const
    {
        GraphTransformConfigParser p;
        return p.parse(transform);
    }

    Q_INVOKABLE bool graphTransformsAreEquivalent(const QString& a, const QString& b) const
    {
        GraphTransformConfigParser pa;
        GraphTransformConfigParser pb;
        if(!pa.parse(a) || !pb.parse(b))
            return false;

        return pa.result().equals(pb.result(), "ignoreInertFlags"_no);
    }

    // As the Document functions of the same names
    Q_INVOKABLE QString stringForExpression(const QString& string) const
    {
        return LexyConfigGrammar::stringForExpression(string);
    }

    Q_INVOKABLE QString attributeNameForExpression(const QString& attributeName) const
    {
        return Attribute::attributeNameForExpression(attributeName);
    }

    Q_INVOKABLE QVariantMap transformDisplayText() const
    {
        return
        {
            {u"usingAttributes"_s, TransformDisplayText::usingAttributes()},
            {u"withParameters"_s, TransformDisplayText::withParameters()},
            {u"whereCondition"_s, TransformDisplayText::whereCondition()},
            {u"parameter"_s, TransformDisplayText::parameter()}
        };
    }

    Q_INVOKABLE QVariantMap opDisplayText(const QString& op) const
    {
        auto text = GraphTransformConfigParser::opDisplayText(op);
        return {{u"name"_s, text._name}, {u"phrase"_s, text._phrase}};
    }

    // Of the attributes of _graphModel
    Q_INVOKABLE QString attributeDisplayName(const QString& attributeName) const
    {
        return _graphModel->graphModel().attributeDisplayName(attributeName);
    }

    // As Document::parseVisualisation
    Q_INVOKABLE QVariantMap parseVisualisation(const QString& visualisation) const
    {
        VisualisationConfigParser p;
        if(p.parse(visualisation))
            return p.result().asVariantMap();

        return {};
    }

    // As Document::availableAttributesModel, but with the attributes of _graphModel, which
    // are those it declares, such as NodeName, along with those added in applicationAvailable
    Q_INVOKABLE AvailableAttributesModel* availableAttributesModel(int elementTypes, int valueTypes,
        int skipFlags, const QStringList& skipAttributeNames) const
    {
        // The caller takes ownership
        return new AvailableAttributesModel(_graphModel->graphModel(), nullptr,
            static_cast<ElementType>(elementTypes), static_cast<ValueType>(valueTypes),
            static_cast<AttributeFlag>(skipFlags), skipAttributeNames);
    }

    // As each of Document::enrichmentTableModels; the caller takes ownership
    Q_INVOKABLE EnrichmentTableModel* enrichmentTableModel(const QString& selectionA, const QString& selectionB) const
    {
        auto* tableModel = new EnrichmentTableModel;
        tableModel->setSelectionDisplayNames(selectionA, selectionB);

        return tableModel;
    }

    // Enough significant rows to overfill a view, with selections of very different lengths
    Q_INVOKABLE void fillEnrichmentTable(EnrichmentTableModel* tableModel) const
    {
        const QStringList selections{u"Fruit"_s, u"Beverages"_s, u"Fish and fish products"_s, u"Cereals and cereal products"_s};

        EnrichmentTableModel::Table data;
        data.reserve(60u);
        for(int i = 0; i < 60; i++)
        {
            data.push_back({selections.at(i % selections.size()), u"Q%1"_s.arg(i),
                u"%1 of 142"_s.arg(i), u"%1 ± 1.51 of 142"_s.arg(i * 0.37), 2.0, 0.01, 0.02});
        }

        tableModel->setTableData(std::move(data), u"A"_s, u"B"_s);
    }

    Q_INVOKABLE void setEnrichmentSelectionDisplayNames(EnrichmentTableModel* tableModel,
        const QString& selectionA, const QString& selectionB) const
    {
        tableModel->setSelectionDisplayNames(selectionA, selectionB);
    }

    // As a plugin's table of node attributes, of _tableGraphModel; the caller takes ownership
    Q_INVOKABLE NodeAttributeTableModel* nodeAttributeTableModel()
    {
        _tableDocument->clearSelectedNodes();

        auto* tableModel = new NodeAttributeTableModel;
        tableModel->initialise(_tableDocument.get(), &_tableGraphModel->graphModel().userNodeData());

        // The table is filled when the transformed graph changes, as it does once loaded
        _tableGraphModel->applyTransforms({uR"(RemoveNodes where $NodeName == "a")"_s});
        _tableGraphModel->applyTransforms({});

        return tableModel;
    }

    // The table has a row for each selected node
    Q_INVOKABLE void selectAllTableNodes(NodeAttributeTableModel* tableModel)
    {
        _tableDocument->selectionManager()->selectAllNodes();
        tableModel->onSelectionChanged();
    }

public slots:
    void applicationAvailable()
    {
        TestEnvironment::initialise();

        _graphModel = std::make_unique<TestGraphModel>(QStringList{u"a-b"_s});
        // As loaded by a plugin, which declares the attribute's display name
        _graphModel->addNodeAttribute<QString>(u"NodeName"_s, {{u"a"_s, u"a"_s}, {u"b"_s, u"b"_s}});
        _graphModel->graphModel().attributeByName(u"NodeName"_s)->setDisplayName(u"Node Name"_s);
        _graphModel->addNodeAttribute<double>(u"Score"_s, {{u"a"_s, 1.0}, {u"b"_s, 2.0}});
        _graphModel->addNodeAttribute<double>(u"Weight"_s, {{u"a"_s, 1.0}, {u"b"_s, 2.0}});
        _graphModel->addNodeAttribute<double>(u"Rank %1"_s, {{u"a"_s, 1.0}, {u"b"_s, 2.0}});
        _graphModel->addNodeAttribute<QString>(u"A\\B"_s, {{u"a"_s, u"x"_s}, {u"b"_s, u"y"_s}});
        _graphModel->addEdgeAttribute<double>(u"EdgeWeight"_s, {{{u"a"_s, u"b"_s}, 1.0}});

        // A column is widened to fit its name, so with ever longer names last, a table
        // that has only loaded some of its columns misjudges its width
        QStringList attributes;
        attributes.reserve(10u);
        for(int i = 0; i < 10; i++)
            attributes.append(u"short%1 %2"_s.arg(i).arg(i));
        for(int i = 0; i < 10; i++)
            attributes.append(u"longerName%1%2 %3"_s.arg(i).arg(QString(static_cast<qsizetype>(i) * 4, u'x')).arg(i));

        const auto attributeGml = attributes.join(u" "_s);

        // Enough nodes that their rows can be scrolled
        QStringList nodes;
        nodes.reserve(26u);
        for(int i = 0; i < 26; i++)
            nodes.append(uR"(node [ id %1 label "%2" %3 ])"_s.arg(i).arg(QChar{u'a' + i}).arg(attributeGml));

        const auto gml = u"graph [ %1 ]"_s.arg(nodes.join(u" "_s)).toUtf8();

        _tableGraphModel = TestGraphModel::parse(gml, [](auto* userNodeData, auto* userEdgeData)
            { return std::make_unique<GmlFileParser>(userNodeData, userEdgeData); });
        _tableDocument = std::make_unique<TestDocument>(*_tableGraphModel);

        QCoreApplication::installTranslator(&_clusterNameTranslator);

        const auto clustersGml = uR"(graph
[
    node [ id 0 label "a" ]
    node [ id 1 label "b" ]
    node [ id 2 label "c" ]
    node [ id 3 label "d" ]
    node [ id 4 label "e" ]
    edge [ source 0 target 1 ]
    edge [ source 1 target 2 ]
    edge [ source 2 target 0 ]
    edge [ source 3 target 4 ]
])"_s.toUtf8();

        if(!createApplication() || !open(write(u"clusters.gml"_s, clustersGml), u"GML"_s, u"Generic"_s) ||
            !execute([this] { _document->update({u"LouvainCluster"_s}); }))
        {
            qFatal("Couldn't open the clustered document");
        }
    }

    void qmlEngineAvailable(QQmlEngine* engine)
    {
        engine->rootContext()->setContextProperty(u"testHelper"_s, this);
    }
};
} // namespace

int main(int argc, char** argv)
{
    // The enrichment heat map is a QCustomPlot, which is a QWidget
    const QApplication app(argc, argv);

    QTEST_SET_MAIN_SOURCE_PATH
    Setup setup;
    return quick_test_main_with_setup(argc, argv, "graphia", QUICK_TEST_SOURCE_DIR, &setup);
}

#include "tst_qml.moc"
