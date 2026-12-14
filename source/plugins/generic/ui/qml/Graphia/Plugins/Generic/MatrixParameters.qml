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

import QtQuick.Controls
import QtQuick
import QtQml
import QtQuick.Layouts
import QtQuick.Window

import Graphia.Controls
import Graphia.Plugins
import Graphia.Utils
import Graphia.Loading
import Graphia.SharedTypes

BaseParameterDialog
{
    id: root

    title: qsTr("Matrix Parameters")

    minimumWidth: tabularDataParser.binaryMatrix ? 480 : 640
    minimumHeight:
    {
        let height = tabularDataParser.binaryMatrix ? 240 : 520;
        if(tabularDataParser.warning) height += 40;
        return height;
    }

    onMinimumWidthChanged:
    {
        if(root.width < root.minimumWidth)
            root.width = root.minimumWidth;
    }

    onMinimumHeightChanged:
    {
        if(root.height < root.minimumHeight)
            root.height = root.minimumHeight;
    }

    maximumHeight: tabularDataParser.binaryMatrix ? minimumHeight : (1 << 24) - 1

    property bool _graphEstimatePerformed: false

    AdjacencyMatrixTabularDataParser
    {
        id: tabularDataParser

        property var adjustedGraphSizeEstimate:
        {
            let estimate = graphSizeEstimate;

            if(estimate.keys === undefined)
                return estimate;

            if(ignoreLoopEdgesCheckbox.checked)
            {
                estimate.numNodes = estimate.numNodesWithoutLoops;
                estimate.numEdges = estimate.numEdgesWithoutLoops;
                estimate.numUniqueEdges = estimate.numUniqueEdgesWithoutLoops;
            }

            let skip = estimate.keys.reduce((n, x) =>
                n + (x < minimumThresholdSpinBox.value), 0);

            estimate.keys.splice(0, skip);
            estimate.numNodes.splice(0, skip);
            estimate.numEdges.splice(0, skip);
            estimate.numUniqueEdges.splice(0, skip);

            return estimate;
        }

        property int numNodes:
        {
            if(!root._graphEstimatePerformed)
                return 0;

            return adjustedGraphSizeEstimate.numNodes[0];
        }

        property int numEdges:
        {
            if(!root._graphEstimatePerformed)
                return 0;

            return ignoreDuplicateEdgesCheckbox.checked ?
                tabularDataParser.adjustedGraphSizeEstimate.numUniqueEdges[0] :
                tabularDataParser.adjustedGraphSizeEstimate.numEdges[0];
        }

        readonly property int _warningThreshold: 5e6

        property bool nodesWarning: numNodes > _warningThreshold
        property bool edgesWarning: numEdges > _warningThreshold
        property bool warning: nodesWarning || edgesWarning

        onDataLoaded: { root.parameters.data = tabularDataParser.data; }
    }

    ColumnLayout
    {
        id: loadingInfo

        anchors.fill: parent
        anchors.margins: Constants.margin
        visible: !tabularDataParser.complete || tabularDataParser.failed

        Item { Layout.fillHeight: true }

        Text
        {
            Layout.fillWidth: true

            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap

            text:
            {
                if(tabularDataParser.failed)
                {
                    let failureMessage = Utils.format(qsTr("Failed to Load {0}"), NativeUtils.baseFileNameForUrl(root.url));

                    if(tabularDataParser.failureReason.length > 0)
                        failureMessage += Utils.format(qsTr(":\n\n{0}"), tabularDataParser.failureReason);
                    else
                        failureMessage += qsTr(".");

                    return failureMessage;
                }

                return Utils.format(qsTr("Loading {0}…"), NativeUtils.baseFileNameForUrl(root.url));
            }
        }

        RowLayout
        {
            Layout.alignment: Qt.AlignHCenter

            ProgressBar
            {
                visible: !tabularDataParser.failed
                value: tabularDataParser.progress >= 0.0 ? tabularDataParser.progress / 100.0 : 0.0
                indeterminate: tabularDataParser.progress < 0.0
            }

            Button
            {
                text: tabularDataParser.failed ? qsTr("Close") : qsTr("Cancel")
                onClicked:
                {
                    if(!tabularDataParser.failed)
                        tabularDataParser.cancelParse();

                    root.close();
                }
            }
        }

        Item { Layout.fillHeight: true }
    }

    ColumnLayout
    {
        anchors.fill: parent
        anchors.margins: Constants.margin

        visible: !loadingInfo.visible

        ColumnLayout
        {
            Layout.fillHeight: true

            spacing: Constants.spacing

            RowLayout
            {
                Layout.fillWidth: true

                Text
                {
                    wrapMode: Text.WordWrap
                    textFormat: Text.StyledText
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop

                    text: qsTr("An adjacency matrix is a square matrix used to represent a graph. " +
                        "The elements of the matrix indicate whether pairs of nodes are adjacent or " +
                        "not in the graph, i.e. the nodes are connected via edges.")
                }

                Image
                {
                    Layout.minimumWidth: 80
                    Layout.minimumHeight: 80

                    sourceSize.width: 80
                    sourceSize.height: 80
                    source: "matrix.svg"
                }
            }

            // Filler
            Item
            {
                Layout.fillHeight: true
                visible: tabularDataParser.binaryMatrix
            }

            RowLayout
            {
                visible: !tabularDataParser.binaryMatrix

                CheckBox
                {
                    id: filterEdgesCheckbox
                    text: qsTr("Filter Edges")
                }

                HelpTooltip
                {
                    title: qsTr("Filter Edges")
                    Text
                    {
                        wrapMode: Text.WordWrap
                        text: qsTr("This matrix is non-binary, i.e. non-zero cells indicate the " +
                            "strength of the relationship between entities. In some circumstances it may be " +
                            "advantageous to filter edges below a specified minimum absolute threshold, " +
                            "which is enabled here.")
                    }
                }
            }

            ColumnLayout
            {
                id: thresholdSelection

                visible: !tabularDataParser.binaryMatrix
                enabled: filterEdgesCheckbox.checked

                Layout.fillWidth: true
                Layout.fillHeight: true

                RowLayout
                {
                    Layout.fillWidth: true

                    Text { text: qsTr("Minimum:") }

                    DoubleSpinBox
                    {
                        id: minimumThresholdSpinBox

                        implicitWidth: 90

                        from: initialThresholdSpinBox.from
                        to: initialThresholdSpinBox.to

                        decimals: Utils.decimalPointsForRange(from, to);
                        stepSize: Utils.incrementForRange(from, to);
                        editable: true

                        onValueChanged:
                        {
                            root.parameters.minimumThreshold = value;

                            // When the minimum value is increased beyond the initial
                            // value, the latter can get (visually) lost against the extreme
                            // left of the plot, so just punt it over a bit
                            let range = to - value;
                            let adjustedInitial = value + (range * 0.1);

                            if(initialThresholdSpinBox.value <= adjustedInitial)
                                initialThresholdSpinBox.value = adjustedInitial;
                        }
                    }

                    HelpTooltip
                    {
                        title: qsTr("Minimum Threshold Value")
                        Text
                        {
                            wrapMode: Text.WordWrap
                            text: qsTr("The minimum threshold value above which an edge " +
                                "will be created in the graph. Using a lower minimum value will " +
                                "increase the compute and memory requirements.")
                        }
                    }

                    RangeSlider
                    {
                        id: minimumSlider

                        Layout.fillWidth: true
                        Layout.minimumWidth: 50

                        from: initialThresholdSpinBox.from
                        to: initialThresholdSpinBox.to

                        first.value: minimumThresholdSpinBox.value
                        first.onValueChanged:
                        {
                            minimumThresholdSpinBox.value = first.value;
                        }

                        second.value: initialThresholdSpinBox.value
                        second.onValueChanged:
                        {
                            initialThresholdSpinBox.value = second.value;
                        }
                    }

                    Text { text: qsTr("Initial:") }

                    DoubleSpinBox
                    {
                        id: initialThresholdSpinBox

                        implicitWidth: 90

                        from:
                        {
                            if(tabularDataParser.graphSizeEstimate.keys !== undefined)
                                return tabularDataParser.graphSizeEstimate.keys[0];

                            return 0.0;
                        }

                        to:
                        {
                            if(tabularDataParser.graphSizeEstimate.keys !== undefined)
                            {
                                return tabularDataParser.graphSizeEstimate.keys[
                                    tabularDataParser.graphSizeEstimate.keys.length - 1];
                            }

                            return 0.0;
                        }

                        decimals: Utils.decimalPointsForRange(from, to);
                        stepSize: Utils.incrementForRange(from, to);
                        editable: true

                        onValueChanged:
                        {
                            root.parameters.initialThreshold = value;
                            graphSizeEstimatePlot.threshold = value;
                        }
                    }

                    HelpTooltip
                    {
                        title: qsTr("Threshold")
                        Text
                        {
                            wrapMode: Text.WordWrap
                            text: qsTr("The initial threshold determines the size of the resultant graph. " +
                                "A lower value filters fewer edges, and results in a larger graph. " +
                                "This value can be changed later, after the graph has been created.")
                        }
                    }
                }

                GraphSizeEstimatePlot
                {
                    id: graphSizeEstimatePlot

                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    visible: tabularDataParser.graphSizeEstimate.keys !== undefined

                    graphSizeEstimate: tabularDataParser.adjustedGraphSizeEstimate
                    uniqueEdgesOnly: ignoreDuplicateEdgesCheckbox.checked

                    onThresholdChanged: { initialThresholdSpinBox.value = threshold; }
                }
            }

            RowLayout
            {
                CheckBox
                {
                    id: ignoreDuplicateEdgesCheckbox
                    text: qsTr("Ignore Duplicate Edges")
                    onCheckedChanged: { root.parameters.skipDuplicates = checked; }
                }

                HelpTooltip
                {
                    Layout.rightMargin: Constants.spacing * 2

                    title: qsTr("Ignore Duplicate Edges")
                    Text
                    {
                        wrapMode: Text.WordWrap
                        text: qsTr("Adjacency matrices are often presented in a symmetric fashion; " +
                            "that is to say that for every non-zero cell in the matrix with a value, " +
                            "there exists a partner cell reflected across the matrix's diagonal. In " +
                            "terms of representing the matrix as a graph, the net result is that every " +
                            "pair of nodes are connected by two edges. Often this is undesirable. " +
                            "Selecting this option avoids this. In the case where the pair of weights " +
                            "differ, the larger of the absolute values is used.")
                    }
                }

                CheckBox
                {
                    id: ignoreLoopEdgesCheckbox
                    text: qsTr("Ignore Loop Edges")
                    onCheckedChanged: { root.parameters.skipLoops = checked; }
                }

                HelpTooltip
                {
                    title: qsTr("Ignore Loop Edges")
                    Text
                    {
                        wrapMode: Text.WordWrap
                        text: qsTr("A loop edge connects a node to itself. In an adjacency matrix, " +
                            "loop edges come from the non-zero cells on the matrix's diagonal. These " +
                            "are often undesirable, for instance when the matrix holds similarities, " +
                            "as each node is then entirely similar to itself. Selecting this option " +
                            "ignores them.")
                    }
                }
            }

            // Filler
            Item
            {
                Layout.fillHeight: true
                visible: tabularDataParser.binaryMatrix
            }

            Text
            {
                Layout.fillWidth: true
                textFormat: Text.RichText
                wrapMode: Text.WordWrap

                text:
                {
                    let summaryString = "";
                    let normalFont = "<font>";
                    let warningFont = "<font color=\"red\">";

                    if(tabularDataParser.adjustedGraphSizeEstimate.keys !== undefined)
                    {
                        let nodesFont = tabularDataParser.nodesWarning ? warningFont : normalFont;
                        let edgesFont = tabularDataParser.edgesWarning ? warningFont : normalFont;

                        let sizeTemplate = !tabularDataParser.binaryMatrix ?
                            qsTr("Estimated Pre-Transform Graph Size: {0}{3} Nodes{2}, {1}{4} Edges{2}") :
                            qsTr("Estimated Graph Size: {0}{3} Nodes{2}, {1}{4} Edges{2}");

                        summaryString += Utils.format(sizeTemplate, nodesFont, edgesFont, "</font>",
                            NativeUtils.formatNumberSIPostfix(tabularDataParser.numNodes),
                            NativeUtils.formatNumberSIPostfix(tabularDataParser.numEdges));

                        if(tabularDataParser.warning)
                        {
                            summaryString += Utils.format(qsTr("<br><br>{0}" +
                                "WARNING: This is a very large graph which has the potential " +
                                "to exhaust system resources and lead to instability " +
                                "or freezes."), warningFont);

                            if(!tabularDataParser.binaryMatrix)
                            {
                                summaryString += " " +
                                    qsTr("Increasing the Minimum Correlation Value will " +
                                    "usually reduce the graph size.");
                            }

                            summaryString += "</font>";
                        }
                    }

                    return summaryString;
                }
            }
        }

        RowLayout
        {
            Layout.alignment: Qt.AlignRight
            Layout.topMargin: Constants.spacing

            Button
            {
                Layout.alignment: Qt.AlignRight
                text: qsTr("OK")
                onClicked:
                {
                    root.parameters.filterEdges = filterEdgesCheckbox.checked && !tabularDataParser.binaryMatrix;

                    root.accepted();
                    root.close();
                }
            }

            Button
            {
                Layout.alignment: Qt.AlignRight
                text: qsTr("Cancel")
                onClicked:
                {
                    root.rejected();
                    root.close();
                }
            }
        }
    }

    onInitialised:
    {
        parameters =
        {
            minimumThreshold: 0.0,
            initialThreshold: 0.0,
            filterEdges: false,
            skipDuplicates: false,
            skipLoops: false
        };
    }

    Connections
    {
        target: tabularDataParser

        function onGraphSizeEstimateChanged()
        {
            if(root._graphEstimatePerformed)
                return;

            root._graphEstimatePerformed = true;
            graphSizeEstimatePlot.threshold =
                (initialThresholdSpinBox.to - initialThresholdSpinBox.from) * 0.5;
            minimumThresholdSpinBox.value = initialThresholdSpinBox.from;
        }

        function onAllEdgesDuplicatedChanged()
        {
            ignoreDuplicateEdgesCheckbox.checked = tabularDataParser.allEdgesDuplicated;
        }

        function onAllNodesHaveLoopsChanged()
        {
            ignoreLoopEdgesCheckbox.checked = tabularDataParser.allNodesHaveLoops;
        }
    }

    onVisibleChanged:
    {
        if(visible)
        {
            root._graphEstimatePerformed = false;
            ignoreDuplicateEdgesCheckbox.checked = false;
            ignoreLoopEdgesCheckbox.checked = false;
            filterEdgesCheckbox.checked = false;

            if(NativeUtils.urlIsValid(root.url))
                tabularDataParser.parse(root.url);
            else
                console.log("ERROR: url is invalid");
        }
    }
}
