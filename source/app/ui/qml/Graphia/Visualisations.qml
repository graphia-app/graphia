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

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Graphia.Controls
import Graphia.Utils

Item
{
    id: root
    width: layout.width
    height: layout.height

    property Document document
    property ApplicationWindow mainWindow: null

    property color enabledTextColor
    property color disabledTextColor
    property color heldColor

    Component
    {
        id: createVisualisationDialog
        CreateVisualisationDialog { document: root.document }
    }

    Component
    {
        id: gradientSelectorComponent
        GradientSelector
        {
            onAccepted:
            {
                if(applied)
                    return;

                let visualisation = list.itemAt(visualisationIndex);
                visualisation.parameters["gradient"] = root.document.stringForExpression(configuration);
                visualisation.updateExpression();
            }

            onRejected:
            {
                if(applied)
                    root.document.rollback();
            }

            onApplyClicked: (alreadyApplied) =>
            {
                let visualisation = list.itemAt(visualisationIndex);
                visualisation.parameters["gradient"] = root.document.stringForExpression(configuration);
                if(visualisation.updateExpression(alreadyApplied))
                    applied = true;
            }
        }
    }

    function createGradientSelector(index)
    {
        return Utils.createWindow(root, gradientSelectorComponent, {visualisationIndex: index}, false);
    }

    Component
    {
        id: paletteSelectorComponent
        PaletteSelector
        {
            onAccepted:
            {
                if(applied)
                    return;

                let visualisation = list.itemAt(visualisationIndex);
                visualisation.parameters["palette"] = root.document.stringForExpression(configuration);
                visualisation.updateExpression();
            }

            onRejected:
            {
                if(applied)
                    root.document.rollback();
            }

            onApplyClicked: (alreadyApplied) =>
            {
                let visualisation = list.itemAt(visualisationIndex);
                visualisation.parameters["palette"] = root.document.stringForExpression(configuration);
                if(visualisation.updateExpression(alreadyApplied))
                    applied = true;
            }
        }
    }

    function createPaletteSelector(index)
    {
        return Utils.createWindow(root, paletteSelectorComponent, {visualisationIndex: index}, false);
    }

    Component
    {
        id: mappingSelectorComponent
        MappingSelector
        {
            onAccepted:
            {
                if(applied)
                    return;

                let visualisation = list.itemAt(visualisationIndex);
                visualisation.parameters["mapping"] = root.document.stringForExpression(configuration);
                visualisation.updateExpression();
            }

            onRejected:
            {
                if(applied)
                    root.document.rollback();

                let visualisation = list.itemAt(visualisationIndex);
                visualisation.setupMappingMenuItems();
            }

            onApplyClicked: (alreadyApplied) =>
            {
                let visualisation = list.itemAt(visualisationIndex);
                visualisation.parameters["mapping"] = root.document.stringForExpression(configuration);
                if(visualisation.updateExpression(alreadyApplied))
                    applied = true;
            }
        }
    }

    function createMappingSelector(index)
    {
        return Utils.createWindow(root, mappingSelectorComponent, {visualisationIndex: index}, false);
    }

    ColumnLayout
    {
        id: layout
        spacing: 0

        RowLayout
        {
            Layout.alignment: Qt.AlignRight
            spacing: 0

            Text
            {
                id: visualisationSummaryText

                color: enabled ? root.enabledTextColor : root.disabledTextColor
                visible: panel.hidden && list.count > 0
                text:
                {
                    return list.count === 1 ? qsTr("1 visualisation") :
                        qsTr("%n visualisations", "", list.count);
                }
            }

            ButtonMenu
            {
                id: addVisualisationButton

                visible: !visualisationSummaryText.visible
                text: qsTr("Add Visualisation")
                font.bold: true

                textColor: enabled ? root.enabledTextColor : root.disabledTextColor
                hoverColor: root.heldColor

                onClicked: (mouse) => { Utils.createWindow(root, createVisualisationDialog); }
            }

            FloatingButton
            {
                visible: list.count > 0
                icon.name: panel.hidden ? "go-top" : "go-bottom"
                text: panel.hidden ? qsTr("Show") : qsTr("Hide")

                onClicked:
                {
                    if(panel.hidden)
                        panel.show();
                    else
                        panel.hide();
                }
            }
        }

        SlidingPanel
        {
            id: panel

            Layout.alignment: Qt.AlignBottom | Qt.AlignRight
            alignment: Qt.AlignBottom

            item: DraggableList
            {
                id: list

                component: Component
                {
                    Visualisation
                    {
                        visualisations: root
                        document: root.document
                        enabledTextColor: root.enabledTextColor
                        disabledTextColor: root.disabledTextColor
                        hoverColor: root.heldColor
                    }
                }

                model: root.document.visualisations
                heldColor: root.heldColor

                alignment: Qt.AlignRight

                canMove: !root.document.busy
                onItemMoved: (from, to) => { root.document.moveVisualisation(from, to); }
            }
        }
    }

    Hubble
    {
        mainWindow: root.mainWindow
        title: qsTr("Add Visualisation")
        alignment: Qt.AlignRight | Qt.AlignTop
        edges: Qt.RightEdge | Qt.BottomEdge
        target: addVisualisationButton
        tooltipMode: true
        RowLayout
        {
            spacing: Constants.spacing
            Column
            {
                Image
                {
                    anchors.horizontalCenter: parent.horizontalCenter
                    source: "qrc:///imagery/visualisations.svg"
                    mipmap: true
                    fillMode: Image.PreserveAspectFit
                    width: 200
                }
                Text
                {
                    text: qsTr("A graph with Colour, Size and Text <br>visualisations applied")
                }
            }
            Text
            {
                Layout.preferredWidth: 500
                wrapMode: Text.WordWrap
                textFormat: Text.StyledText
                text: qsTr("Visualisations allow for the display of attribute values by modifying the appearance of the graph elements. " +
                      "Node or edge <b>Colour</b>, <b>Size</b> and <b>Text</b> can all be linked to an attribute. " +
                      "Visualisations can be created here or existing ones modified.")
            }
        }
    }
}
