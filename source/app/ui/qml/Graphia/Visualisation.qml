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

import Graphia.Controls
import Graphia.SharedTypes
import Graphia.Utils

Item
{
    id: root

    width: row.width
    height: row.height

    property var visualisations: null
    property Document document: null

    property color enabledTextColor
    property color disabledTextColor
    property color hoverColor
    property color textColor: enabledMenuItem.checked ? enabledTextColor : disabledTextColor

    MouseArea
    {
        anchors.fill: row

        onClicked: (mouse) =>
        {
            if(mouse.button === Qt.RightButton)
                hamburger.menu.popup();
        }

        onDoubleClicked: (mouse) => { root.toggle(); }

        // Pass presses on to parent (DraggableList)
        onPressed: (mouse) => { mouse.accepted = false; }
    }

    RowLayout
    {
        id: row

        AlertIcon
        {
            id: alertIcon
            visible: false
        }

        TreeComboBox
        {
            id: attributeList

            implicitWidth: 180
            model: root.similarAttributes
            enabled: !root.isFlagSet("disabled") && root._valid
            placeholderText: root.attributeName

            onSelectedValueChanged:
            {
                if(selectedValue !== undefined)
                    root.updateExpression();
            }

            prettifyFunction: (name) => root.document.attributeDisplayName(name)

            Preferences
            {
                section: "misc"
                property alias visualisationAttributeSortOrder: attributeList.ascendingSortOrder
                property alias visualisationAttributeSortBy: attributeList.sortRoleName
            }
        }

        NamedIcon
        {
            visible: iconName.length > 0
            enabled: enabledMenuItem.checked
            iconName:
            {
                if(!root._valid || root.channel.length === 0)
                    return "applications-other";

                if(root.channel === "SharedText")
                    return "shared-text";

                if(root.channel === "Text")
                    return "format-text-bold";

                if(root.channel === "Size")
                {
                    if(root.attributeElementType === ElementType.Node)
                        return "node-size";
                    else if(root.attributeElementType === ElementType.Edge)
                        return "edge-size";

                    // Element type not known (probably because the visualisation is erroring)
                    return "view-fullscreen";
                }

                if(root.channel === "TextColour")
                    return "text-color";

                if(root.channel === "TextSize")
                    return "text-size";

                return "";
            }
        }

        function showGradientSelector()
        {
            let gradientSelector = root.visualisations.createGradientSelector(root.index);
            Utils.centreWindow(gradientSelector);
            gradientSelector.open(gradientKey.configuration);
        }

        GradientKey
        {
            id: gradientKey
            visible: false
            enabled: enabledMenuItem.checked && !root._error

            keyWidth: 100

            textColor: root.textColor
            hoverColor: root.hoverColor

            invert: root.isFlagSet("invert");

            minimum: root._visualisationInfo.minimumNumericValue ?? 0.0
            maximum: root._visualisationInfo.maximumNumericValue ?? 0.0

            mappedMinimum: root._visualisationInfo.mappedMinimumNumericValue ?? 0.0
            mappedMaximum: root._visualisationInfo.mappedMaximumNumericValue ?? 0.0

            showLabels:
            {
                return !root.isFlagSet("disabled") && !root._error &&
                    (root._visualisationInfo.hasNumericRange !== undefined &&
                    root._visualisationInfo.hasNumericRange) &&
                    // If the visualisation has been applied to multiple components,
                    // then there are multiple ranges; don't show any labels
                    (root._visualisationInfo.numApplications !== undefined &&
                    root._visualisationInfo.numApplications === 1);
            }

            onClicked: (mouse) =>
            {
                if(mouse.button === Qt.LeftButton)
                    row.showGradientSelector();
                else
                    mouse.accepted = false;
            }
        }

        function showPaletteSelector()
        {
            let paletteSelector = root.visualisations.createPaletteSelector(root.index);
            Utils.centreWindow(paletteSelector);
            let document = root.document;
            let attributeName = root.attributeName;
            paletteSelector.open(paletteKey.configuration, root._stringValues,
                (value) => document.attributeDisplayValue(attributeName, value));
        }

        PaletteKey
        {
            id: paletteKey
            visible: false
            enabled: enabledMenuItem.checked && !root._error

            textColor: root.textColor
            hoverColor: root.hoverColor

            stringValues: root._stringValues
            valueDisplayFunction: (value) => root.document.attributeDisplayValue(root.attributeName, value)

            onClicked: (mouse) =>
            {
                if(mouse.button === Qt.LeftButton)
                    row.showPaletteSelector();
                else
                    mouse.accepted = false;
            }
        }

        Hamburger
        {
            id: hamburger

            implicitWidth: 20
            implicitHeight: 15
            color: root.disabledTextColor
            hoverColor: root.enabledTextColor
            propogatePresses: true

            menu: Menu
            {
                id: optionsMenu
                Component.onCompleted: { MenuUtils.fitToItems(this); }

                MenuItem
                {
                    id: enabledMenuItem

                    text: qsTr("Enabled")
                    checkable: true

                    onCheckedChanged:
                    {
                        root.setFlag("disabled", !checked);
                        root.updateExpression();
                    }
                }

                MenuItem
                {
                    text: qsTr("Edit…")
                    Component.onCompleted:
                    {
                        MenuUtils.showMenuItemWhen(optionsMenu, this, () => gradientKey.visible || paletteKey.visible);
                    }
                    enabled: visible && enabledMenuItem.checked && !root._error

                    onTriggered:
                    {
                        if(gradientKey.visible)
                            row.showGradientSelector();
                        else if(paletteKey.visible)
                            row.showPaletteSelector();
                    }
                }

                property bool _showMappingOptions:
                {
                    return root.document.visualisationChannelAllowsMapping(root.channel) &&
                        root.attributeValueType === ValueType.Numerical;
                }

                MenuSeparator
                {
                    Component.onCompleted: { MenuUtils.showMenuItemWhen(optionsMenu, this, () => optionsMenu._showMappingOptions); }
                }

                MenuItem
                {
                    id: invertMenuItem

                    text: qsTr("Invert")
                    checkable: true
                    enabled: visible && enabledMenuItem.checked && !root._error

                    Component.onCompleted: { MenuUtils.showMenuItemWhen(optionsMenu, this, () => optionsMenu._showMappingOptions); }

                    onCheckedChanged:
                    {
                        root.setFlag("invert", checked);
                        root.updateExpression();
                    }
                }

                ButtonGroup { buttons: [minmaxMenuItem, stddevMenuItem, customMappingMenuItem] }

                MenuItem
                {
                    id: minmaxMenuItem
                    text: qsTr("Min/Max")
                    enabled: visible && enabledMenuItem.checked && !root._error

                    // This is the default when there is no mapping
                    checked: root.parameters.mapping === undefined

                    checkable: true

                    Component.onCompleted: { MenuUtils.showMenuItemWhen(optionsMenu, this, () => optionsMenu._showMappingOptions); }

                    onTriggered:
                    {
                        root.parameters["mapping"] = "\"{\\\"type\\\":\\\"minmax\\\",\\\"exponent\\\":1}\"";
                        root.updateExpression();
                    }
                }

                MenuItem
                {
                    id: stddevMenuItem
                    text: qsTr("Standard Deviation")
                    enabled: visible && enabledMenuItem.checked && !root._error

                    checkable: true

                    Component.onCompleted: { MenuUtils.showMenuItemWhen(optionsMenu, this, () => optionsMenu._showMappingOptions); }

                    onTriggered:
                    {
                        root.parameters["mapping"] = "\"{\\\"type\\\":\\\"stddev\\\",\\\"exponent\\\":1}\"";
                        root.updateExpression();
                    }
                }

                MenuItem
                {
                    id: customMappingMenuItem

                    text: qsTr("Custom Mapping…")

                    checkable: true

                    enabled: visible && enabledMenuItem.checked && !root._error &&
                        root._visualisationInfo.hasNumericRange !== undefined &&
                        root._visualisationInfo.hasNumericRange
                    Component.onCompleted: { MenuUtils.showMenuItemWhen(optionsMenu, this, () => optionsMenu._showMappingOptions); }

                    onTriggered:
                    {
                        let mappingSelector = root.visualisations.createMappingSelector(root.index);
                        Utils.centreWindow(mappingSelector);
                        mappingSelector.values = root.document.visualisationNumericValuesAtIndex(root.index);
                        mappingSelector.invert = root.isFlagSet("invert");

                        if(root.parameters.mapping !== undefined)
                            mappingSelector.initialise(Utils.unescapeQuotes(root.parameters["mapping"]));
                        else
                            mappingSelector.reset();

                        mappingSelector.show();
                        mappingSelector.raise();
                    }
                }

                MenuSeparator
                {
                    Component.onCompleted: { MenuUtils.showMenuItemWhen(optionsMenu, this, () => optionsMenu._showMappingOptions); }
                }

                MenuItem
                {
                    id: perComponentMenuItem

                    text: qsTr("Apply Per Component")
                    checkable: true
                    enabled: visible && enabledMenuItem.checked && !root._error

                    Component.onCompleted: { MenuUtils.showMenuItemWhen(optionsMenu, this, () => optionsMenu._showMappingOptions); }

                    onCheckedChanged:
                    {
                        root.setFlag("component", checked);
                        root.updateExpression();
                    }
                }

                property bool _showAssignByOptions:
                {
                    if(!paletteKey.visible)
                        return false;

                    return root.attributeValueType === ValueType.String;
                }

                ButtonGroup { buttons: [sortByValueMenuItem, sortBySharedValuesMenuItem] }

                MenuSeparator
                {
                    Component.onCompleted: { MenuUtils.showMenuItemWhen(optionsMenu, this, () => optionsMenu._showAssignByOptions); }
                }

                MenuItem
                {
                    id: sortByValueMenuItem

                    enabled: visible && enabledMenuItem.checked && !root._error
                    Component.onCompleted: { MenuUtils.showMenuItemWhen(optionsMenu, this, () => optionsMenu._showAssignByOptions); }

                    text: qsTr("By Value")
                    checkable: true
                }

                MenuItem
                {
                    id: sortBySharedValuesMenuItem

                    enabled: visible && enabledMenuItem.checked && !root._error
                    Component.onCompleted: { MenuUtils.showMenuItemWhen(optionsMenu, this, () => optionsMenu._showAssignByOptions); }

                    text: qsTr("By Quantity")
                    checkable: true

                    onCheckedChanged:
                    {
                        root.setFlag("assignByQuantity", checked);
                        root.updateExpression();
                    }
                }

                MenuSeparator
                {
                    Component.onCompleted: { MenuUtils.showMenuItemWhen(optionsMenu, this, () => optionsMenu._showAssignByOptions); }
                }

                MenuItem
                {
                    text: qsTr("Delete")
                    icon.name: "edit-delete"

                    onTriggered:
                    {
                        root.document.removeVisualisation(root.index);
                        root.document.update();
                    }
                }
            }
        }
    }

    property bool ready: false

    function toggle()
    {
        if(!enabledMenuItem.enabled)
            return;

        setFlag("disabled", !isFlagSet("disabled"));
        root.updateExpression();
    }

    property list<string> flags: []
    function setFlag(flag, value)
    {
        if(!ready)
            return;

        if(value)
        {
            flags.push(flag);
            flags = flags.filter((e, i) =>
            {
                return flags.lastIndexOf(e) === i;
            });
        }
        else
        {
            flags = flags.filter((e) =>
            {
                return e !== flag;
            });
        }
    }

    function isFlagSet(flag)
    {
        return flags.includes(flag);
    }

    property string attributeName

    property var similarAttributes: null
    function updateSimilarAttributes()
    {
        if(document.attributeExists(attributeName))
            similarAttributes = document.attributesSimilarTo(attributeName);

        // The attribute doesn't exist, so we work backwards to provide some sensible options
        else if(root.channel === "Size")
            similarAttributes = document.availableAttributesModel(ElementType.NodeAndEdge, ValueType.Numerical);
        else if(root.parameters !== undefined && root.parameters.hasOwnProperty("gradient"))
            similarAttributes = document.availableAttributesModel(ElementType.NodeAndEdge, ValueType.Numerical);
        else if(root.parameters !== undefined && root.parameters.hasOwnProperty("palette"))
            similarAttributes = document.availableAttributesModel(ElementType.NodeAndEdge, ValueType.String);
        else
            similarAttributes = document.availableAttributesModel();
    }

    onAttributeNameChanged:
    {
        updateSimilarAttributes();
        updateAttributeTypes();
    }

    Connections
    {
        target: root.document

        function onAttributesChanged()
        {
            root.updateSimilarAttributes();
            root.updateAttributeTypes();
        }

        function onVisualisationsChanged() { if(root.ready) root.refreshVisualisationInfo(); }
    }

    property int attributeValueType: ValueType.Unknown
    property int attributeElementType: ElementType.None

    function updateAttributeTypes()
    {
        let attribute = document.attribute(attributeName);
        if(!attribute.isValid)
        {
            attributeValueType = ValueType.Unknown;
            attributeElementType = ElementType.None;
            return;
        }

        if(attribute.valueType === ValueType.Float || attribute.valueType === ValueType.Int)
            attributeValueType = ValueType.Numerical;
        else
            attributeValueType = attribute.valueType;

        attributeElementType = attribute.elementType;
    }

    property string channel
    property var parameters

    function updateExpression(replaceLastCommand = false)
    {
        if(!ready)
            return false;

        let flagsString = "";
        if(flags.length > 0)
            flagsString = "[" + flags.toString() + "] ";

        let newAttributeName = attributeList.selectedValue ?
            attributeList.selectedValue :
            document.attributeNameForExpression(root.attributeName);
        let newExpression = flagsString + newAttributeName + " " + document.stringForExpression(channel);

        if(Object.keys(parameters).length !== 0)
            newExpression += " with";

        for(const [key, parameter] of Object.entries(parameters))
            newExpression += " " + key + " = " + parameter;

        value = newExpression;
        document.setVisualisation(index, value);
        return document.update([], [], replaceLastCommand);
    }

    property var _visualisationInfo: ({})
    property list<string> _stringValues: []

    function refreshVisualisationInfo()
    {
        if(document.hasVisualisationInfo() && index >= 0)
        {
            root._visualisationInfo = document.visualisationInfoAtIndex(index);
            root._stringValues = document.visualisationStringValuesAtIndex(index);
        }
        else
        {
            root._visualisationInfo = {};
            root._stringValues = [];
        }

        setVisualisationInfo(root._visualisationInfo);
        _error = root._visualisationInfo.alertType === AlertType.Error;
        _valid = document.visualisationIsValid(value);
    }

    function setVisualisationInfo(visualisationInfo)
    {
        switch(visualisationInfo.alertType)
        {
        case AlertType.Error:
            alertIcon.type = "error";
            alertIcon.text = visualisationInfo.alertText;
            alertIcon.visible = true;
            break;

        case AlertType.Warning:
            alertIcon.type = "warning";
            alertIcon.text = visualisationInfo.alertText;
            alertIcon.visible = true;
            break;

        default:
        case AlertType.None:
            alertIcon.visible = false;
        }
    }

    function setupMappingMenuItems()
    {
        if(parameters.mapping === undefined)
        {
            minmaxMenuItem.checked = true;
            return;
        }

        let mappingString = Utils.unescapeQuotes(parameters["mapping"]);
        let mapping = JSON.parse(mappingString);

        if(mapping.exponent !== undefined && mapping.exponent !== 1.0)
            customMappingMenuItem.checked = true;
        else if(mapping.type !== undefined)
        {
            if(mapping.type === "minmax")
                minmaxMenuItem.checked = true;
            else if(mapping.type === "stddev")
                stddevMenuItem.checked = true;
        }
        else
            customMappingMenuItem.checked = true;
    }

    function parseParameters()
    {
        gradientKey.visible = false;
        paletteKey.visible = false;

        for(const [key, value] of Object.entries(parameters ?? {}))
        {
            let unescaped = Utils.unescapeQuotes(value);

            switch(key)
            {
            case "gradient":
                gradientKey.configuration = unescaped;
                gradientKey.visible = true;
                break;

            case "palette":
                paletteKey.configuration = unescaped;
                paletteKey.visible = true;
                break;

            case "mapping":
                setupMappingMenuItems();
                break;
            }
        }
    }

    property bool _error: false
    property bool _valid: true
    property int index: -1
    property string value
    onValueChanged:
    {
        if(!ready)
        {
            let visualisationConfig = document.parseVisualisation(value);

            flags = visualisationConfig.flags;
            attributeName = visualisationConfig.attribute;
            channel = visualisationConfig.channel;
            parameters = visualisationConfig.parameters;

            refreshVisualisationInfo();

            parseParameters();

            enabledMenuItem.checked = !isFlagSet("disabled");
            invertMenuItem.checked = isFlagSet("invert");
            perComponentMenuItem.checked = isFlagSet("component");
            sortByValueMenuItem.checked = !isFlagSet("assignByQuantity");
            sortBySharedValuesMenuItem.checked = isFlagSet("assignByQuantity");

            if(attributeList.model !== null)
                attributeList.select(attributeList.model.find(attributeName));

            ready = true;
        }
    }
}
