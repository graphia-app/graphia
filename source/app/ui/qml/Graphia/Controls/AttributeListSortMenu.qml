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

import Graphia.Utils

MouseArea
{
    id: root

    property var attributeList

    anchors.fill: parent
    propagateComposedEvents: true
    acceptedButtons: Qt.RightButton

    Menu
    {
        id: contextMenu
        Component.onCompleted: { MenuUtils.fitToItems(this); }

        Menu
        {
            id: sortRoleMenu
            title: qsTr("Sort By")
            ButtonGroup { id: sortByButtonGroup }

            Component
            {
                id: sortByComponent

                MenuItem
                {
                    checkable: true
                    ButtonGroup.group: sortByButtonGroup
                }
            }

            Component.onCompleted:
            {
                MenuUtils.fitToItems(this);

                let items =
                [
                    {text: qsTr("Name"),         roleName: "display"},
                    {text: qsTr("Element Type"), roleName: "elementType"},
                    {text: qsTr("Value Type"),   roleName: "valueType"},
                    {text: qsTr("User Defined"), roleName: "userDefined"}
                ];

                for(const item of items)
                {
                    let roleName = item.roleName;

                    let menuItem = sortByComponent.createObject(root) as MenuItem;
                    menuItem.text = item.text;
                    menuItem.checked = Qt.binding(() =>
                    {
                        return root.attributeList.sortRoleName === roleName;
                    });
                    menuItem.triggered.connect(() =>
                    {
                        root.attributeList.clearSelection();
                        root.attributeList.sortRoleName = roleName;
                    });

                    sortRoleMenu.addItem(menuItem);
                }
            }
        }

        Menu
        {
            id: sortAscendingMenu
            title: qsTr("Sort Order")
            ButtonGroup { id: sortOrderButtonGroup }

            Component
            {
                id: sortAscendingComponent

                MenuItem
                {
                    checkable: true
                    ButtonGroup.group: sortOrderButtonGroup
                }
            }

            Component.onCompleted:
            {
                MenuUtils.fitToItems(this);

                let items =
                [
                    {text: qsTr("Ascending"),  ascendingSortOrder: true},
                    {text: qsTr("Descending"), ascendingSortOrder: false}
                ];

                for(const item of items)
                {
                    let ascendingSortOrder = item.ascendingSortOrder;

                    let menuItem = sortAscendingComponent.createObject(root) as MenuItem;
                    menuItem.text = item.text;
                    menuItem.checked = Qt.binding(() =>
                    {
                        return root.attributeList.ascendingSortOrder === ascendingSortOrder;
                    });
                    menuItem.triggered.connect(() =>
                    {
                        root.attributeList.ascendingSortOrder = ascendingSortOrder;
                    });

                    sortAscendingMenu.addItem(menuItem);
                }
            }
        }
    }

    onClicked: (mouse) => { contextMenu.popup(); }
}
