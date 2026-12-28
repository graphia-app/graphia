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

import "TransformConfig.js" as TransformConfig

Item
{
    id: root

    width: row.width
    height: row.height

    property Document document: null

    property color enabledTextColor
    property color disabledTextColor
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

        NamedIcon
        {
            implicitWidth: 16
            implicitHeight: 16
            iconName: "pin"
            visible: root.pinned
        }

        NamedIcon
        {
            implicitWidth: 16
            implicitHeight: 16
            iconName: "view-refresh"
            visible: root.repeating
        }

        RowLayout
        {
            enabled: enabledMenuItem.checked

            // Hack to force the row to always be at least the height of a TextField
            // (so that when the Transform is locked, it doesn't change height)
            TextField { id: dummyField; visible: false }
            Rectangle { implicitHeight: dummyField.height }

            Loader
            {
                id: expressionLoader
                active: false

                sourceComponent: RowLayout
                {
                    id: expression
                    Component.onCompleted: { root.build(expression); }
                }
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
                    id: lockedMenuItem

                    text: qsTr("Locked")
                    checkable: true

                    onCheckedChanged:
                    {
                        root.setFlag("locked", checked);
                        root.updateExpression();
                    }
                }

                MenuItem
                {
                    id: repeatingMenuItem

                    text: qsTr("Apply Repeatedly")
                    checkable: true

                    onCheckedChanged:
                    {
                        root.setFlag("repeating", checked);
                        root.updateExpression();
                    }
                }

                MenuItem
                {
                    id: pinnedMenuItem

                    text: qsTr("Pinned To Bottom")
                    checkable: true

                    onCheckedChanged:
                    {
                        root.setFlag("pinned", checked);
                        root.updateExpression();
                    }
                }

                MenuItem
                {
                    text: qsTr("Delete")
                    icon.name: "edit-delete"

                    onTriggered:
                    {
                        root.document.removeGraphTransform(root.index);
                        root.document.update();
                    }
                }
            }
        }
    }

    property bool ready: false

    property bool pinned: { return isFlagSet("pinned"); }
    property bool repeating: { return isFlagSet("repeating"); }

    function toggle()
    {
        if(!enabledMenuItem.enabled)
            return;

        setFlag("disabled", !isFlagSet("disabled"));
        updateExpression();
    }

    function toggleLock()
    {
        if(!lockedMenuItem.enabled)
            return;

        setFlag("locked", !isFlagSet("locked"));
        updateExpression();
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

    property string template
    property var _parameterComponents

    function updateExpression()
    {
        if(!ready)
            return;

        let expandedTemplate = template;

        expandedTemplate = expandedTemplate.replace(/%(\d+)/g,
        (match, index) =>
        {
            if(index > _parameterComponents.length)
            {
                console.log("Template argument index is out of range " + index + " > " +
                    _parameterComponents.length);
                return match;
            }

            let parameterComponent = _parameterComponents[index - 1];
            let value = parameterComponent.value;
            return value ?? match;
        });

        // Unescape literal % in the original template
        expandedTemplate = expandedTemplate.replace(/%\!/g, "%");

        let flagsString = "";
        if(flags.length > 0)
            flagsString = "[" + flags.toString() + "] ";

        value = flagsString + expandedTemplate;

        // Applying the expression destroys this item, which may still be handling the edit
        Qt.callLater(applyExpression);
    }

    function applyExpression()
    {
        document.setGraphTransform(index, value);
        document.update();
    }

    function setAlertIcon(transformInfo)
    {
        switch(transformInfo.alertType)
        {
        case AlertType.Error:
            alertIcon.type = "error";
            alertIcon.text = transformInfo.alertText;
            alertIcon.visible = true;
            break;

        case AlertType.Warning:
            alertIcon.type = "warning";
            alertIcon.text = transformInfo.alertText;
            alertIcon.visible = true;
            break;

        default:
        case AlertType.None:
            alertIcon.visible = false;
        }
    }

    function refreshTransformInfo()
    {
        if(!document.graphTransformIsValid(value))
            return;

        if(document.hasTransformInfo() && index >= 0)
            setAlertIcon(document.transformInfoAtIndex(index));
        else
            setAlertIcon({"alertType": AlertType.None});
    }

    Connections
    {
        target: root.document
        function onTransformsChanged() { if(root.ready) root.refreshTransformInfo(); }

        function onAttributesChanged(addedNames, removedNames)
        {
            if(!root.ready)
                return;

            let referenced = name => root._referencedAttributeNames.includes(name);
            if(addedNames.some(referenced) || removedNames.some(referenced))
            {
                // Force a rebuild
                expressionLoader.active = false;
                expressionLoader.active = true;
            }
        }
    }

    property list<string> _referencedAttributeNames: []

    function build(expression)
    {
        _referencedAttributeNames = document.attributeNamesReferencedBy(value);

        if(document.graphTransformIsValid(value))
        {
            refreshTransformInfo();

            let transformConfig = new TransformConfig.Create(index, document, value);
            flags = transformConfig.flags;
            template = transformConfig.template;

            transformConfig.toComponents(document, expression, root,
                isFlagSet("locked"), updateExpression);
            _parameterComponents = transformConfig.parameters;
        }
        else
        {
            let detail = document.hasTransformInfo() && index >= 0 ?
                document.transformInfoAtIndex(index).alertText : "";

            setAlertIcon(
            {
                "alertType": AlertType.Error,
                "alertText": qsTr("This transform expression is invalid") + "\n" +
                    (detail.length > 0 ? Utils.format(qsTr("(Reason: {0})"), detail) + "\n" : "") +
                    qsTr("Please send a screenshot to the developers")
            });

            flags = [];
            template = "";
            _parameterComponents = [];

            TransformConfig.addLabelTo(detail.length > 0 ?
                Utils.format(qsTr("{0}: {1}"), detail, value) :
                Utils.format(qsTr("Invalid Expression: {0}"), value), expression, root);
        }
    }

    property int index: -1
    property string value
    onValueChanged:
    {
        if(!ready)
        {
            expressionLoader.active = true;

            enabledMenuItem.checked = !isFlagSet("disabled");
            lockedMenuItem.checked = isFlagSet("locked");
            repeatingMenuItem.checked = isFlagSet("repeating");
            pinnedMenuItem.checked = isFlagSet("pinned");
            ready = true;
        }
    }
}
