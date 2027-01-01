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
import QtTest

import Graphia

TestCase
{
    id: root
    name: "Visualisations"

    readonly property Document document: testHelper.clusteredDocument

    ApplicationWindow
    {
        id: window
        width: 600
        height: 400
        visible: true

        Visualisations { id: visualisations; document: root.document; mainWindow: window }
    }

    function findButton(item, text)
    {
        if(item instanceof Button && item.text === text)
            return item;

        for(let child of item.children)
        {
            let found = findButton(child, text);
            if(found !== null)
                return found;
        }

        return null;
    }

    function waitForCommands() { tryCompare(document, "busy", false); }

    function click(selector, text)
    {
        let button = findButton(selector.contentItem, text);
        verify(button !== null);
        button.clicked();
    }

    function openSelector(type, configuration)
    {
        let selector = null;

        switch(type)
        {
        case "gradient":
            selector = visualisations.createGradientSelector(0);
            selector.open(configuration);
            break;

        case "palette":
            selector = visualisations.createPaletteSelector(0);
            selector.open(configuration, ["Cluster 1", "Cluster 2"]);
            break;

        case "mapping":
            selector = visualisations.createMappingSelector(0);
            selector.values = [1, 2];
            selector.initialise(configuration);
            selector.show();
            break;
        }

        return selector;
    }

    readonly property var selectors:
    [
        {
            tag: "gradient", attribute: "NodeDegree",
            configuration: '{"0":"#000000","1":"#ffffff"}', otherConfiguration: '{"0":"#ff0000","1":"#0000ff"}',
            editedConfiguration: '{"0":"#00ff00","1":"#0000ff"}'
        },
        {
            tag: "palette", attribute: "LouvainCluster",
            configuration: '{"autoColors":["#ff0000"]}', otherConfiguration: '{"autoColors":["#0000ff"]}',
            editedConfiguration: '{"autoColors":["#00ff00"]}'
        },
        {
            tag: "mapping", attribute: "NodeDegree",
            configuration: '{"type":"stddev","exponent":1}', otherConfiguration: '{"type":"minmax","exponent":2}',
            editedConfiguration: '{"type":"minmax","exponent":4}'
        }
    ]

    // Adds a visualisation, configured using the selector
    function configureVisualisation(data)
    {
        document.update([], [data.attribute + " Colour"]);
        waitForCommands();

        let selector = openSelector(data.tag, data.configuration);
        click(selector, qsTr("OK"));
        waitForCommands();

        compare(document.visualisations.length, 1);
        verify(document.visualisations[0].includes(data.tag));
    }

    function test_cancelAfterApplyingNoChange_data() { return selectors; }
    function test_cancelAfterApplyingNoChange(data)
    {
        configureVisualisation(data);
        let configured = document.visualisations.slice();

        let selector = openSelector(data.tag, data.configuration);
        click(selector, qsTr("Apply"));
        waitForCommands();
        click(selector, qsTr("Cancel"));
        waitForCommands();
        compare(document.visualisations.slice(), configured);
    }

    function test_cancelAfterApplyingWhileBusy_data() { return selectors; }
    function test_cancelAfterApplyingWhileBusy(data)
    {
        configureVisualisation(data);
        let configured = document.visualisations.slice();

        let selector = openSelector(data.tag, data.otherConfiguration);
        document.startTestCommand();
        verify(document.busy);
        click(selector, qsTr("Apply"));
        compare(document.visualisations.slice(), configured);
        document.cancelCommand();
        waitForCommands();

        click(selector, qsTr("Apply"));
        waitForCommands();
        verify(document.visualisations[0] !== configured[0]);
        click(selector, qsTr("Cancel"));
        waitForCommands();
        compare(document.visualisations.slice(), configured);
    }

    function test_editAfterApplying_data() { return selectors; }
    function test_editAfterApplying(data)
    {
        configureVisualisation(data);
        let configured = document.visualisations.slice();

        let selector = openSelector(data.tag, data.otherConfiguration);
        click(selector, qsTr("Apply"));
        waitForCommands();

        selector.configuration = data.editedConfiguration;
        click(selector, qsTr("OK"));
        waitForCommands();
        verify(document.visualisations[0].includes(document.stringForExpression(data.editedConfiguration)));

        // Both changes are undone as one
        document.undo();
        waitForCommands();
        compare(document.visualisations.slice(), configured);
    }

    function cleanup()
    {
        document.removeVisualisation(0);
        document.update();
        waitForCommands();
    }
}
