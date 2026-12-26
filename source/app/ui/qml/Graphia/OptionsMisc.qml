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

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Graphia
import Graphia.Controls
import Graphia.Utils

Item
{
    id: root

    property Application application: null

    Preferences
    {
        id: misc
        section: "misc"

        property alias focusFoundNodes: focusFoundNodesCheckbox.checked
        property alias focusFoundComponents: focusFoundComponentsCheckbox.checked
        property alias stayInComponentMode: stayInComponentModeCheckbox.checked
        property alias disableHubbles: disableHubblesCheckbox.checked
        property alias maxUndoLevels: maxUndoSpinBox.value
        property alias panGestureZooms: panGestureZoomsCheckbox.checked
    }

    Preferences
    {
        id: visuals
        section: "visuals"
        property alias enableAntialiasing: enableAntialiasingCheckbox.checked
        property alias improveStaticImages: improveStaticImagesCheckbox.checked
        property int ambientOcclusion
    }

    Preferences
    {
        id: find
        section: "find"

        property alias findByAttributeSortLexically: fbavSortStyleCombobox.lexical
    }

    implicitWidth: layout.implicitWidth + (Constants.margin * 2)

    RowLayout
    {
        id: layout

        anchors.fill: parent
        anchors.margins: Constants.margin
        spacing: Constants.spacing

        ColumnLayout
        {
            spacing: Constants.spacing

            Label
            {
                font.bold: true
                text: qsTr("Find")
            }

            CheckBox
            {
                id: focusFoundNodesCheckbox
                text: qsTr("Focus Found Nodes")
            }

            CheckBox
            {
                id: focusFoundComponentsCheckbox
                enabled: focusFoundNodesCheckbox.checked
                text: qsTr("Switch Modes When Finding")
            }

            CheckBox
            {
                id: stayInComponentModeCheckbox

                Layout.leftMargin: Constants.margin * 2

                enabled: focusFoundNodesCheckbox.checked &&
                    focusFoundComponentsCheckbox.checked
                text: qsTr("…But Not From Component Mode")
            }

            RowLayout
            {
                Label { text: qsTr("Sort Find By Attribute:") }

                ComboBox
                {
                    id: fbavSortStyleCombobox

                    implicitContentWidthPolicy: ComboBox.WidestText

                    model: [qsTr("By Quantity"), qsTr("By Value")]

                    property bool lexical
                    onLexicalChanged: { currentIndex = lexical ? 1 : 0; }
                    onCurrentIndexChanged: { lexical = (currentIndex !== 0); }
                }
            }

            Label
            {
                Layout.topMargin: Constants.margin * 2

                font.bold: true
                text: qsTr("User Interface")
            }

            CheckBox
            {
                id: panGestureZoomsCheckbox
                text: qsTr("Trackpad Pan Gesture Zooms")
            }

            Label
            {
                Layout.topMargin: Constants.margin * 2

                font.bold: true
                text: qsTr("Help")
            }

            CheckBox
            {
                id: disableHubblesCheckbox
                text: qsTr("Disable Extended Help Tooltips")
            }

            Item { Layout.fillHeight: true }
        }

        ColumnLayout
        {
            spacing: Constants.spacing

            Label
            {
                font.bold: true
                text: qsTr("Performance")
            }

            CheckBox
            {
                id: enableAntialiasingCheckbox
                text: qsTr("Enable Antialiasing")
            }

            CheckBox
            {
                id: improveStaticImagesCheckbox
                enabled: enableAntialiasingCheckbox.checked
                text: qsTr("Improve Static Images")
            }

            RowLayout
            {
                Label { text: qsTr("Ambient Occlusion:") }

                ComboBox
                {
                    id: ambientOcclusionCombobox

                    implicitContentWidthPolicy: ComboBox.WidestText

                    model:
                    [
                        {text: qsTr("Off"), value: AmbientOcclusionMode.Off},
                        {text: qsTr("Smooth Shading Only"), value: AmbientOcclusionMode.SmoothShadingOnly},
                        {text: qsTr("Flat Shading Only"), value: AmbientOcclusionMode.FlatShadingOnly},
                        {text: qsTr("On"), value: AmbientOcclusionMode.On}
                    ]
                    textRole: "text"
                    valueRole: "value"

                    Component.onCompleted: { currentIndex = indexOfValue(visuals.ambientOcclusion); }
                    onActivated: { visuals.ambientOcclusion = currentValue; }
                }
            }

            Text
            {
                id: macOsOldHardwareText
                Layout.fillWidth: true
                Layout.preferredWidth: 0

                visible: Qt.platform.os === "osx"

                wrapMode: Text.WordWrap
                textFormat: Text.StyledText

                text: Utils.format(qsTr("Particularly on older hardware, further performance may " +
                    "be gained by running the application in Low Resolution: <a href=\"dummy\">Locate {0} " +
                    "in Finder</a> and choose <b>Get Info</b> from its context menu, " +
                    "then select <b>Open In Low Resolution</b>. Restart {0}."), root.application.name)

                PointingCursorOnHoverLink {}
                onLinkActivated: (link) => { NativeUtils.showAppInFileManager(); }
            }

            Label
            {
                Layout.topMargin: Constants.margin * 2

                font.bold: true
                text: qsTr("Other")
            }

            RowLayout
            {
                Label { text: qsTr("Maximum Undo Levels:") }

                SpinBox
                {
                    id: maxUndoSpinBox

                    editable: true
                    Component.onCompleted: { (contentItem as TextInput).selectByMouse = true; }

                    from: 0
                    to: 50
                }
            }

            Item { Layout.fillHeight: true }
        }
    }
}
