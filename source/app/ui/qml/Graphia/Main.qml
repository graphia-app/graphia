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

import QtQml
import QtQml.Models
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import QtQuick.Dialogs

import Graphia
import Graphia.Controls
import Graphia.Plugins
import Graphia.Utils

ApplicationWindow
{
    id: mainWindow
    visible: false

    width: 1024
    height: 768
    minimumWidth: mainToolBar.visible ? mainToolBar.implicitWidth : 640
    minimumHeight: 480

    readonly property bool maximised: mainWindow.visibility === Window.Maximized

    property TabUI currentTab: tabBar.count > 0 && tabBar.currentIndex < tabLayout.count ?
        tabLayout.get(tabBar.currentIndex) as TabUI : null

    property bool directed: currentTab ? currentTab.document.directed : false

    // Actions the tabs use
    readonly property alias deleteAction: deleteAction
    readonly property alias selectAllAction: selectAllAction
    readonly property alias selectAllVisibleAction: selectAllVisibleAction
    readonly property alias selectNoneAction: selectNoneAction
    readonly property alias invertSelectionAction: invertSelectionAction
    readonly property alias selectSourcesAction: selectSourcesAction
    readonly property alias selectTargetsAction: selectTargetsAction
    readonly property alias selectNeighboursAction: selectNeighboursAction
    readonly property alias repeatLastSelectionAction: repeatLastSelectionAction
    readonly property alias toggleFpsMeterAction: toggleFpsMeterAction
    readonly property alias toggleGraphMetricsAction: toggleGraphMetricsAction
    readonly property alias togglePluginMinimiseAction: togglePluginMinimiseAction
    readonly property alias togglePluginWindowAction: togglePluginWindowAction
    readonly property alias findAction: findAction
    readonly property alias findByAttributeAction: findByAttributeAction

    property list<string> recentFiles: []

    property bool _anyTabsBusy:
    {
        for(let index = 0; index < tabBar.count; index++)
        {
            let tab = tabLayout.get(index) as TabUI;
            if(tab !== null && tab.document.busy)
                return true;
        }

        return false;
    }

    title:
    {
        if(currentTab !== null && currentTab.title.length > 0)
            return Utils.format(qsTr("{0} - {1}"), currentTab.title, application.name);

        return application.name;
    }

    Application { id: application }

    MessageDialog
    {
        id: noUpdatesMessageDialog
        title: qsTr("No Updates")
        text: qsTr("There are no updates available at this time.")
        modality: Qt.ApplicationModal
    }

    // Use Connections to avoid an M16 JS lint error
    Connections
    {
        target: application

        function onNoNewUpdateAvailable(existing)
        {
            if(checkForUpdatesAction.active)
            {
                if(existing)
                {
                    // While there is no /new/ update, there is an existing update
                    // available that the user has previously dismissed
                    newUpdate.visible = true;
                }
                else
                    noUpdatesMessageDialog.open();
            }

            checkForUpdatesAction.active = false;
        }

        function onNewUpdateAvailable()
        {
            checkForUpdatesAction.active = false;
            newUpdate.visible = true;
        }

        function onChangeLogStored()
        {
            changeLog.refresh();
        }

        function onDownloadComplete(url, filename)
        {
            let fileUrl = NativeUtils.urlForFileName(filename);

            if(mainWindow.activeFocusItem !== null)
            {
                mainWindow.processArguments([fileUrl]);
                application.resumeDownload();
            }
            else
                downloadUI.blockedUrl = fileUrl;
        }

        function onDownloadError(url, error)
        {
            errorOpeningFileMessageDialog.text = Utils.format(
                qsTr("{0} could not be opened:\n\n{1}"), mainWindow.userTextForUrl(url), error);
            errorOpeningFileMessageDialog.open();
        }
    }

    Tracking
    {
        id: tracking

        applicationRef: application

        anchors.fill: parent

        visible: !validValues

        onTrackingDataEntered: { submit(); }

        function submit()
        {
            if(!validValues)
                return;

            application.submitTrackingData();

            // Deal with any arguments now that
            // we've collected a tracking identity
            mainWindow.processOnePendingArgument();
        }
    }

    function currentState()
    {
        let s = tabBar.count + " tabs";

        for(let index = 0; index < tabBar.count; index++)
        {
            if(s.length !== 0)
                s += "\n\n";

            s += "Tab " + index + ": ";
            let tab = tabLayout.get(index) as TabUI;
            if(tab === null)
            {
                s += "null";
                continue;
            }

            s += tab.title;
            s += "\n\n" + tab.document.graphSizeSummary();
            s += "\n\nParse Log:\n" + tab.document.log;

            let stack = tab.document.commandStackSummary();
            if(stack.length > 0)
                s += "\n\nCommand Stack:\n" + stack;

            let listToString = (list, title) =>
            {
                if(list.length > 0)
                {
                    s += "\n\n" + title;
                    for(const item of list)
                        s += "\n  " + item;
                }
            };

            listToString(tab.document.transforms, "Transforms:");
            listToString(tab.document.visualisations, "Visualisations:");
        }

        s += "\n\nEnvironment:\n" + mainWindow.environment;

        return s;
    }

    property list<string> _processedArguments: []
    property list<string> _pendingArguments: []

    // This is called with the arguments of a second instance of the app,
    // when it starts then immediately exits
    function processArguments(arguments)
    {
        _pendingArguments.push(...arguments);
        processOnePendingArgument();
    }

    function processOnePendingArgument()
    {
        if(_pendingArguments.length === 0)
            return;

        let argument = "";
        do
        {
            // Pop
            argument = _pendingArguments[0];
            _pendingArguments.shift();
            _processedArguments.push(argument);
        }
        while(argument[0] === "-" && _pendingArguments.length > 0);

        // Ignore option style arguments
        if(argument.length === 0 || argument[0] === "-")
            return;

        let url = NativeUtils.urlForUserInput(argument);
        Qt.callLater(() =>
        {
            // Queue this up to do later in the event loop, in case there
            // is any other plugin initialisation to do be done beforehand
            openUrl(url, true);
        });
    }

    Component.onCompleted:
    {
        if(misc.recentFiles.length > 0)
            mainWindow.recentFiles = JSON.parse(misc.recentFiles);
        else
            mainWindow.recentFiles = [];

        if(windowPreferences.width !== undefined &&
           windowPreferences.height !== undefined &&
           windowPreferences.x !== undefined &&
           windowPreferences.y !== undefined)
        {
            mainWindow.width = windowPreferences.width;
            mainWindow.height = windowPreferences.height;
            mainWindow.x = windowPreferences.x;
            mainWindow.y = windowPreferences.y;

            // Make sure that the window doesn't appear off screen
            // This is basically a workaround for QTBUG-58419
            let rightEdge = mainWindow.x + mainWindow.width;
            let bottomEdge = mainWindow.y + mainWindow.height;

            if(mainWindow.x < 0)
                mainWindow.x = 0;
            else if(rightEdge > Screen.desktopAvailableWidth)
                mainWindow.x -= (rightEdge - Screen.desktopAvailableWidth);

            if(mainWindow.y < 0)
                mainWindow.y = 0;
            else if(bottomEdge > Screen.desktopAvailableHeight)
                mainWindow.y -= (bottomEdge - Screen.desktopAvailableHeight);
        }

        if(Qt.platform.os === "wasm")
            mainWindow.showFullScreen();
        else if(windowPreferences.maximised)
        {
            if(Qt.platform.os === "linux")
            {
                // Workaround for https://gitlab.gnome.org/GNOME/mutter/-/work_items/3385
                mainWindow.show();
                Qt.callLater(mainWindow.showMaximized);
            }
            else
                mainWindow.showMaximized();
        }
        else
            mainWindow.showNormal();

        // Arguments minus the executable
        _pendingArguments = Qt.application.arguments.slice(1);

        if(!misc.hasSeenTutorial)
        {
            let exampleFile = application.resourceFile("examples/Tutorial.graphia");

            if(NativeUtils.fileExists(exampleFile))
            {
                // Add it to the pending arguments, because it's highly
                // likely we're currently showing the tracking UI
                _pendingArguments.push(exampleFile);
            }
        }

        tracking.submit();
    }

    property bool _restartOnExit: false

    function restart()
    {
        _restartOnExit = true;
        mainWindow.close();
    }

    onClosing: (close) =>
    {
        if(tabBar.count > 0)
        {
            // Capture _restartOnExit so that we can restore its value after a non-cancel exit
            const restartOnExit = _restartOnExit;
            let closeTabFunction = () =>
            {
                tabBar.removeTab(0);
                _restartOnExit = restartOnExit;

                // callLater is used because (apparently) ApplicationWindow::close()
                // doesn't like to be invoked recursively
                Qt.callLater(mainWindow.close);
            };

            // Reset the value of _restartOnExit so that if the user cancels an exit, any
            // subsequent future exit doesn't then also restart
            _restartOnExit = false;

            // If any tabs are open, close the first one and cancel the window close, followed
            // by (recursive) calls to closeTabFunction, assuming the user doesn't cancel
            tabBar.closeTab(0, closeTabFunction);

            close.accepted = false;
            return;
        }

        if(enrichmentResultsInstance)
        {
            // Prevent any further access to enrichmentResults during destruction
            enrichmentResultsInstance.models = [];
        }

        windowPreferences.maximised = mainWindow.maximised;

        if(!mainWindow.maximised)
        {
            windowPreferences.width = mainWindow.width;
            windowPreferences.height = mainWindow.height;
            windowPreferences.x = mainWindow.x;
            windowPreferences.y = mainWindow.y;
        }

        Qt.exit(!_restartOnExit ?
            ExitType.NormalExit :
            ExitType.Restart);
    }

    function availableAttributesModel()
    {
        if(!currentTab)
            return null;

        return currentTab.document.availableAttributesModel();
    }

    function find(term, options, attributeNames, findSelectStyle)
    {
        if(!currentTab || currentTab.document.busy)
            return null;

        currentTab.hideFind();
        return currentTab.document.find(term, options, attributeNames, findSelectStyle);
    }

    function selectByAttributeValue(attributeName, value)
    {
        if(!currentTab || currentTab.document.busy)
            return null;

        currentTab.hideFind();
        return currentTab.document.selectByAttributeValue(attributeName, value);
    }

    MessageDialog
    {
        id: errorOpeningFileMessageDialog
        title: qsTr("Error Opening File")
        modality: Qt.ApplicationModal

        onVisibleChanged:
        {
            // Even if a file failed to load, there may be more to process
            if(!visible)
                mainWindow.processOnePendingArgument();
        }
    }

    Component
    {
        id: optionsDialog

        OptionsDialog
        {
            applicationRef: application

            enabled: !mainWindow._anyTabsBusy
        }
    }

    Component
    {
        id: aboutDialog

        AboutDialog
        {
            applicationRef: application

            onHiddenSwitchActivated:
            {
                console.log("Debug menu enabled");
                mainWindow.debugMenuUnhidden = true;
            }
        }
    }

    Component
    {
        id: aboutPluginsDialog
        AboutPluginsDialog {}
    }

    ChangeLog { id: changeLog }
    Component
    {
        id: latestChangesDialog
        LatestChangesDialog
        {
            text: changeLog.text
            version: application.version
        }
    }

    readonly property string environment: application.environment.join("\n")

    Component
    {
        id: environmentDialog
        TextDialog
        {
            title: qsTr("Environment")
            text: mainWindow.environment
        }
    }

    Component
    {
        id: openGLInfoDialog
        TextDialog
        {
            title: qsTr("OpenGL Info")
            text: application.openGLInfo
        }
    }

    Component
    {
        id: showPaletteDialog
        ShowPaletteDialog {}
    }

    Component
    {
        id: provenanceLogDialog
        TextDialog
        {
            title: qsTr("Provenance Log")
            text: mainWindow.currentTab?.document.log ?? ""
        }
    }

    Preferences
    {
        id: windowPreferences
        section: "window"
        property var width
        property var height
        property bool maximised
        property var x
        property var y
    }

    Preferences
    {
        id: misc
        section: "misc"
        property alias showGraphMetrics: toggleGraphMetricsAction.checked

        property string fileOpenInitialFolder
        property string recentFiles
        property bool hasSeenTutorial
        property string update
    }

    Templates { id: templates }

    Preferences
    {
        id: visuals
        section: "visuals"
        property int edgeVisualType:
        {
            return toggleEdgeDirectionAction.checked ?
                EdgeVisualType.Arrow : EdgeVisualType.Cylinder;
        }
        property int showNodeText:
        {
            switch(nodeTextDisplay.checkedAction)
            {
            default:
            case hideNodeTextAction:         return TextState.Off;
            case showFocusedNodeTextAction:  return TextState.Focused;
            case showSelectedNodeTextAction: return TextState.Selected;
            case showAllNodeTextAction:      return TextState.All;
            }
        }
        property int showEdgeText:
        {
            switch(edgeTextDisplay.checkedAction)
            {
            default:
            case hideEdgeTextAction:         return TextState.Off;
            case showSelectedEdgeTextAction: return TextState.Selected;
            case showAllEdgeTextAction:      return TextState.All;
            }
        }
        property alias showMultiElementIndicators: showMultiElementIndicatorsAction.checked
        property alias showEdges: showEdgesAction.checked
        property alias showLoopEdges: showLoopEdgesAction.checked

        property double defaultNormalNodeSize
        property double defaultNormalEdgeSize

        // If the default sizes are changed, reflect the sizes in the current open document,
        // so the user has some idea about what size they're choosing
        onDefaultNormalNodeSizeChanged:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.document.nodeSize = defaultNormalNodeSize;
        }

        onDefaultNormalEdgeSizeChanged:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.document.edgeSize = defaultNormalEdgeSize;
        }
    }

    Preferences
    {
        id: defaults
        section: "defaults"

        function _stringToObject(s)
        {
            let o = {};

            if(s.length > 0)
            {
                try { o = JSON.parse(s); }
                catch(e) { o = {}; }
            }

            return o;
        }

        property string extensions
        function urlTypeFor(extension) { return _stringToObject(defaults.extensions)[extension]; }

        function setUrlTypeFor(extension, urlType)
        {
            let o = _stringToObject(defaults.extensions);
            o[extension] = urlType;
            extensions = JSON.stringify(o);
        }

        property string plugins
        function pluginFor(urlType) { return _stringToObject(defaults.plugins)[urlType]; }

        function setPluginFor(urlType, pluginName)
        {
            let o = _stringToObject(defaults.plugins);
            o[urlType] = pluginName;
            plugins = JSON.stringify(o);
        }
    }

    Preferences
    {
        section: "debug"
        property alias showFpsMeter: toggleFpsMeterAction.checked
        property alias saveGlyphMaps: toggleGlyphmapSaveAction.checked
    }

    function addToRecentFiles(fileUrl)
    {
        if(Qt.platform.os === "wasm")
        {
            console.log("WARNING: Can't call addToRecentFiles under WASM");
            return;
        }

        let fileUrlString = fileUrl.toString();

        // Copy the array
        let localRecentFiles = mainWindow.recentFiles.slice();

        // Remove any duplicates
        let existingIndex = localRecentFiles.indexOf(fileUrlString);
        if(existingIndex >= 0)
            localRecentFiles.splice(existingIndex, 1);

        // Add to the top
        localRecentFiles.unshift(fileUrlString);

        let MAX_RECENT_FILES = 10;
        while(localRecentFiles.length > MAX_RECENT_FILES)
            localRecentFiles.pop();

        mainWindow.recentFiles = localRecentFiles;
        misc.recentFiles = JSON.stringify(localRecentFiles);
    }

    function userTextForUrl(url)
    {
        return NativeUtils.urlIsFile(url) ? NativeUtils.baseFileNameForUrl(url) : url;
    }

    Component
    {
        id: chooserDialogComponent
        ChooserDialog {}
    }

    function openUrl(url, inNewTab)
    {
        // If the URL is empty, avoid doing anything with it
        if(url.toString().trim().length === 0)
            return;

        // The URL is a web link, handle it as such
        if(application.isNativeLink(url))
        {
            if(application.linkVersionFor(url) === 1)
            {
                let arguments = application.linkArgumentsFor(url);
                processArguments(arguments);
            }
            else
            {
                errorOpeningFileMessageDialog.title = qsTr("Unknown URL Scheme");
                errorOpeningFileMessageDialog.text = Utils.format(qsTr("The hyperlink is not of a known version. " +
                    "Please upgrade {0}, or check that the link is well-formed."), application.name);
                errorOpeningFileMessageDialog.open();
            }

            return;
        }

        if(NativeUtils.urlIsFile(url) && !NativeUtils.fileUrlExists(url))
        {
            errorOpeningFileMessageDialog.title = qsTr("File Not Found");
            errorOpeningFileMessageDialog.text =
                Utils.format(qsTr("{0} does not exist."), NativeUtils.baseFileNameForUrl(url));
            errorOpeningFileMessageDialog.open();
            return;
        }

        let types = application.urlTypesOf(url);

        // The application and/or plugins can't load the URL, but it might be downloadable
        if((types.length === 0 || !application.canOpenAnyOf(types)) && NativeUtils.urlIsDownloadable(url))
        {
            application.download(url);
            return;
        }

        if(types.length === 0)
        {
            errorOpeningFileMessageDialog.text = "";

            let failureReasons = application.failureReasons(url);
            if(failureReasons.length === 0)
            {
                errorOpeningFileMessageDialog.title = NativeUtils.urlIsFile(url) ?
                    qsTr("Unknown File Type") : qsTr("Unknown URL Type");
                errorOpeningFileMessageDialog.text = Utils.format(
                    qsTr("{0} cannot be loaded as its type is unknown."), userTextForUrl(url));
            }
            else
            {
                errorOpeningFileMessageDialog.title = qsTr("Failed To Load");
                if(failureReasons.length > 0)
                    errorOpeningFileMessageDialog.text += failureReasons[0];
            }

            errorOpeningFileMessageDialog.open();
            return;
        }

        if(!application.canOpenAnyOf(types))
        {
            errorOpeningFileMessageDialog.title = NativeUtils.urlIsFile(url) ?
                qsTr("Can't Open File") : qsTr("Can't Open URL");
            errorOpeningFileMessageDialog.text = Utils.format(
                qsTr("{0} cannot be loaded."), userTextForUrl(url));

            errorOpeningFileMessageDialog.open();
            return;
        }

        if(types.length > 1)
        {
            let extension = NativeUtils.extensionForUrl(url);
            let defaultType = defaults.urlTypeFor(extension);
            if(defaultType === undefined || !types.includes(defaultType))
            {
                let model = application.urlTypeDetailsModel();
                model.filter = types;

                let urlTypeChooserDialog = Utils.createWindow(mainWindow, chooserDialogComponent,
                {
                    "title": qsTr("Type Ambiguous"),
                    "explanationText": Utils.format(
                        qsTr("{0} may be interpreted as two or more possible formats. " +
                        "Please select how you wish to proceed below."), userTextForUrl(url)),
                    "choiceLabelText": qsTr("Open As:"),
                    "model": model,
                    "displayRole": "individualDescription",
                    "valueRole": "name"
                }, false);

                Utils.centreWindow(urlTypeChooserDialog);
                urlTypeChooserDialog.open((selectedType, remember) =>
                {
                    if(remember)
                        defaults.setUrlTypeFor(extension, selectedType);

                    openUrlOfType(url, selectedType, inNewTab);
                });
            }
            else
                openUrlOfType(url, defaultType, inNewTab);
        }
        else
            openUrlOfType(url, types[0], inNewTab);
    }

    function openUrlOfType(url, type, inNewTab)
    {
        let onSaveConfirmed = () =>
        {
            let pluginNames = application.pluginNames(type);

            if(pluginNames.length > 1)
            {
                let defaultPlugin = defaults.pluginFor(type);
                if(defaultPlugin === undefined || !pluginNames.includes(defaultPlugin))
                {
                    let model = application.pluginDetailsModel();
                    model.filter = pluginNames;

                    let pluginChooserDialog = Utils.createWindow(mainWindow, chooserDialogComponent,
                    {
                        "title": qsTr("Multiple Plugins Applicable"),
                        "explanationText": Utils.format(
                            qsTr("{0} may be loaded by two or more plugins. " +
                            "Please select how you wish to proceed below."), userTextForUrl(url)),
                        "choiceLabelText": qsTr("Open With Plugin:"),
                        "model": model,
                        "displayRole": "displayName",
                        "valueRole": "name"
                    }, false);

                    Utils.centreWindow(pluginChooserDialog);
                    pluginChooserDialog.open((selectedPlugin, remember) =>
                    {
                        if(remember)
                            defaults.setPluginFor(type, selectedPlugin);

                        openUrlOfTypeWithPlugin(url, type, selectedPlugin, inNewTab);
                    });
                }
                else
                    openUrlOfTypeWithPlugin(url, type, defaultPlugin, inNewTab);
            }
            else if(pluginNames.length === 1)
                openUrlOfTypeWithPlugin(url, type, pluginNames[0], inNewTab);
            else
                openUrlOfTypeWithPlugin(url, type, "", inNewTab);
        };

        if(currentTab !== null && !inNewTab)
            currentTab.confirmSave(onSaveConfirmed);
        else
            onSaveConfirmed();
    }

    function openUrlOfTypeWithPlugin(url, type, pluginName, inNewTab)
    {
        let qmlModule = application.qmlModuleForPlugin(pluginName);
        let parametersQmlType = application.parametersQmlTypeForPlugin(pluginName, type);

        if(qmlModule.length > 0 && parametersQmlType.length > 0)
        {
            let component = Qt.createComponent(qmlModule, parametersQmlType);
            if(component.status !== Component.Ready)
            {
                console.log("Error loading parameters QML: " + component.errorString());
                return;
            }

            let parameterDialog = Utils.createWindow(mainWindow, component,
            {
                "url": url,
                "type": type,
                "pluginName": pluginName,
                "pluginDisplayName": application.pluginDisplayName(pluginName),
                "plugin": application.qmlPluginForName(pluginName),
                "inNewTab": inNewTab
            }, false);

            if(!isValidParameterDialog(parameterDialog))
            {
                console.log("Failed to load Parameters dialog for " + pluginName);
                console.log("Parameters QML must use BaseParameterDialog as root object");
                return;
            }

            parameterDialog.accepted.connect(() =>
            {
                openUrlOfTypeWithPluginAndParameters(parameterDialog.url,
                    parameterDialog.type, parameterDialog.pluginName,
                    parameterDialog.parameters, parameterDialog.inNewTab);
            });

            Utils.centreWindow(parameterDialog);
            parameterDialog.initialised();
            parameterDialog.show();
        }
        else
            openUrlOfTypeWithPluginAndParameters(url, type, pluginName, {}, inNewTab);
    }

    function isValidParameterDialog(element)
    {
        if (element['parameters'] === undefined ||
            element['url'] === undefined ||
            element['type'] === undefined ||
            element['pluginName'] === undefined ||
            element['plugin'] === undefined ||
            element['inNewTab'] === undefined ||
            element['show'] === undefined ||
            element['accepted'] === undefined)
        {
            return false;
        }

        return true;
    }

    function openUrlOfTypeWithPluginAndParameters(url, type, pluginName, parameters, inNewTab)
    {
        let openInCurrentTab = () =>
        {
            tabBar.openInCurrentTab(url, type, pluginName, parameters);
        };

        if(currentTab !== null && !inNewTab)
            tabBar.replaceTab(openInCurrentTab);
        else
            tabBar.createTab(openInCurrentTab);
    }

    OpenFileDialog
    {
        id: fileOpenDialog
        nameFilters: application.nameFilters
        onAccepted:
        {
            misc.fileOpenInitialFolder = currentFolder.toString();

            if(type.length !== 0)
                mainWindow.openUrlOfType(selectedFile, type, inTab);
            else
                mainWindow.openUrl(selectedFile, inTab);
        }

        Connections
        {
            target: fileOpenDialog.selectedNameFilter

            function onIndexChanged()
            {
                fileOpenDialog.type = application.urlTypeFor(
                    fileOpenDialog.selectedNameFilter.name,
                    fileOpenDialog.selectedNameFilter.extensions);
            }
        }

        property bool inTab: false
        property string type: ""
    }

    Component
    {
        id: openUrlDialog
        OpenUrlDialog { onAccepted: (url) => { mainWindow.openUrl(url, true); } }
    }

    Action
    {
        id: fileOpenAction
        icon.name: "document-open"
        text: qsTr("&Open…")
        shortcut: "Ctrl+O"
        onTriggered:
        {
            fileOpenDialog.title = qsTr("Open File…");
            // If the tab is currently busy, open in a new tab instead
            fileOpenDialog.inTab = mainWindow.currentTab && mainWindow.currentTab.document.busy;
            fileOpenDialog.type = "";

            if(misc.fileOpenInitialFolder.length > 0)
                fileOpenDialog.currentFolder = misc.fileOpenInitialFolder;

            fileOpenDialog.open();
        }
    }

    Action
    {
        id: fileOpenInTabAction
        icon.name: "tab-new"
        text: qsTr("Open In New &Tab…")
        shortcut: "Ctrl+T"
        onTriggered:
        {
            fileOpenDialog.title = qsTr("Open File In New Tab…");
            fileOpenDialog.inTab = true;
            fileOpenDialog.type = "";

            if(misc.fileOpenInitialFolder.length > 0)
                fileOpenDialog.currentFolder = misc.fileOpenInitialFolder;

            fileOpenDialog.open();
        }
    }

    Action
    {
        id: urlOpenAction
        icon.name: "network-server"
        text: qsTr("Open &URL…")
        onTriggered: { Utils.createWindow(mainWindow, openUrlDialog); }
    }

    Action
    {
        id: fileSaveAction
        icon.name: "document-save"
        text: qsTr("&Save")
        shortcut: "Ctrl+S"
        enabled: mainWindow.currentTab && !mainWindow.currentTab.document.busy
        onTriggered:
        {
            if(mainWindow.currentTab === null)
                return;

            if(Qt.platform.os === "wasm")
                mainWindow.currentTab.saveAsFile();
            else
                mainWindow.currentTab.saveFile();
        }
    }

    Action
    {
        id: fileSaveAsAction
        icon.name: "document-save-as"
        text: qsTr("&Save As…")
        enabled: mainWindow.currentTab && !mainWindow.currentTab.document.busy
        onTriggered:
        {
            if(mainWindow.currentTab === null)
                return;

            mainWindow.currentTab.saveAsFile();
        }
    }

    Action
    {
        id: closeTabAction
        icon.name: "window-close"
        text: qsTr("&Close Tab")
        shortcut: "Ctrl+W"
        enabled: mainWindow.currentTab !== null
        onTriggered: { tabBar.closeTab(tabBar.currentIndex); }
    }

    Action
    {
        id: closeAllTabsAction
        icon.name: "window-close"
        text: qsTr("Close &All Tabs")
        shortcut: "Ctrl+Shift+W"
        enabled: mainWindow.currentTab !== null
        onTriggered:
        {
            if(tabBar.count > 0)
            {
                // If any tabs are open, close the first one...
                tabBar.closeTab(0, () =>
                {
                    // ...then (recursively) resume closing if the user doesn't cancel
                    tabBar.removeTab(0);
                    closeAllTabsAction.trigger();
                });
            }
        }
    }

    Action
    {
        id: quitAction
        icon.name: "application-exit"
        text: qsTr("&Quit")
        shortcut: "Ctrl+Q"
        onTriggered: { mainWindow.close(); }
    }

    Action
    {
        id: undoAction
        icon.name: "edit-undo"
        text: mainWindow.currentTab ? mainWindow.currentTab.document.nextUndoAction : qsTr("&Undo")
        shortcut: "Ctrl+Z"
        enabled: mainWindow.currentTab ? mainWindow.currentTab.document.canUndo : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.document.undo();
        }
    }

    Action
    {
        id: redoAction
        icon.name: "edit-redo"
        text: mainWindow.currentTab ? mainWindow.currentTab.document.nextRedoAction : qsTr("&Redo")
        shortcut: "Ctrl+Shift+Z"
        enabled: mainWindow.currentTab ? mainWindow.currentTab.document.canRedo : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.document.redo();
        }
    }

    Action
    {
        id: deleteAction
        icon.name: "edit-delete"
        text: qsTr("&Delete Selection")
        shortcut: "Del"
        property bool visible: mainWindow.currentTab ?
            mainWindow.currentTab.document.canDeleteSelection : false
        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy && visible : false
        onTriggered: { mainWindow.currentTab.document.deleteSelectedNodes(); }
    }

    Action
    {
        id: selectAllAction
        icon.name: "edit-select-all"
        text: qsTr("Select &All")
        shortcut: "Ctrl+Shift+A"
        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.document.selectAll();
        }
    }

    Action
    {
        id: selectAllVisibleAction
        icon.name: "edit-select-all"
        text: qsTr("Select All &Visible")
        shortcut: "Ctrl+A"
        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.document.selectAllVisible();
        }
    }

    Action
    {
        id: selectNoneAction
        text: qsTr("Select &None")
        shortcut: "Ctrl+N"
        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.document.selectNone();
        }
    }

    Action
    {
        id: selectSourcesAction
        text: qsTr("Select Sources of Selection")
        property bool visible: mainWindow.currentTab ?
            mainWindow.currentTab.document.directed && !mainWindow.currentTab.document.nodeSelectionEmpty : false
        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy && visible : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.selectSources();
        }
    }

    Action
    {
        id: selectTargetsAction
        text: qsTr("Select Targets of Selection")
        property bool visible: mainWindow.currentTab ?
            mainWindow.currentTab.document.directed && !mainWindow.currentTab.document.nodeSelectionEmpty : false
        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy && visible : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.selectTargets();
        }
    }

    Action
    {
        id: selectNeighboursAction
        text: qsTr("Select Neigh&bours of Selection")
        shortcut: "Ctrl+B"
        property bool visible: mainWindow.currentTab ?
            !mainWindow.currentTab.document.nodeSelectionEmpty : false
        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy && visible : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.selectNeighbours();
        }
    }

    Action
    {
        id: repeatLastSelectionAction
        text: mainWindow.currentTab ? mainWindow.currentTab.repeatLastSelectionMenuText :
            qsTr("Repeat Last Selection")

        shortcut: "Ctrl+R"
        enabled: mainWindow.currentTab && mainWindow.currentTab.canRepeatLastSelection
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.repeatLastSelection();
        }
    }

    Action
    {
        id: invertSelectionAction
        text: qsTr("&Invert Selection")
        shortcut: "Ctrl+I"
        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.document.invertSelection();
        }
    }

    Action
    {
        id: findAction
        icon.name: "edit-find"
        text: qsTr("&Find")
        shortcut: "Ctrl+F"
        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.showFind(Find.Simple);
        }
    }

    Action
    {
        id: advancedFindAction
        icon.name: "edit-find"
        text: qsTr("Advanced Find")
        shortcut: "Ctrl+Shift+F"
        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.showFind(Find.Advanced);
        }
    }

    Action
    {
        id: findByAttributeAction
        icon.name: "edit-find-replace"
        text: qsTr("Find By Attribute Value")
        shortcut: "Ctrl+H"
        enabled:
        {
            if(mainWindow.currentTab)
                return !mainWindow.currentTab.document.busy && mainWindow.currentTab.numAttributesWithSharedValues > 0;

            return false;
        }

        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.showFind(Find.ByAttribute);
        }
    }

    Action
    {
        id: prevComponentAction
        text: qsTr("Goto &Previous Component")
        shortcut: "PgUp"
        enabled: mainWindow.currentTab ? mainWindow.currentTab.document.canChangeComponent : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.document.gotoPrevComponent();
        }
    }

    Action
    {
        id: nextComponentAction
        text: qsTr("Goto &Next Component")
        shortcut: "PgDown"
        enabled: mainWindow.currentTab ? mainWindow.currentTab.document.canChangeComponent : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.document.gotoNextComponent();
        }
    }

    Action
    {
        id: optionsAction
        enabled: !mainWindow._anyTabsBusy && !tracking.visible
        icon.name: "applications-system"
        text: qsTr("&Options…")
        onTriggered: { Utils.createWindow(mainWindow, optionsDialog); }
    }

    Action
    {
        id: enrichmentAction
        text: qsTr("Enrichment…")
        enabled: mainWindow.currentTab !== null && !mainWindow.currentTab.document.busy
        onTriggered:
        {
            if(mainWindow.currentTab !== null)
            {
                if(mainWindow.currentTab.document.enrichmentTableModels.length > 0)
                    mainWindow.showEnrichmentResults();
                else
                    Utils.createWindow(mainWindow, enrichmentWizard);
            }
        }
    }

    TextMetrics
    {
        id: elidedNodeName

        elide: Text.ElideMiddle
        elideWidth: 200
        text: searchWebAction.enabled ?
            mainWindow.currentTab.document.nodeName(searchWebAction._selectedNodeId) : ""
    }

    Action
    {
        id: searchWebAction
        text: enabled ? Utils.format(qsTr("Search Web for '{0}'…"), elidedNodeName.elidedText) :
            qsTr("Search Web for Selected Node…")

        property var _selectedNodeId:
        {
            if(mainWindow.currentTab === null || mainWindow.currentTab.document.numHeadNodesSelected !== 1)
                return null;

            return mainWindow.currentTab.document.selectedHeadNodeIds[0];
        }

        enabled: mainWindow.currentTab !== null && _selectedNodeId !== null
        onTriggered:
        {
            mainWindow.currentTab.searchWebForNode(_selectedNodeId);
        }
    }

    function attributeIsEditable(attributeName)
    {
        if(!currentTab || currentTab.document.busy)
            return false;

        let attribute = currentTab.document.attribute(attributeName);
        return attribute.isValid && attribute.editable;
    }

    Component
    {
        id: importAttributesDialog
        ImportAttributesDialog { document: mainWindow.currentTab?.document ?? null }
    }

    OpenFileDialog
    {
        id: importAttributesFileOpenDialog
        nameFilters:
        [
            "All Files (*.csv *.tsv *.ssv *.xlsx)",
            "CSV Files (*.csv)",
            "TSV Files (*.tsv)",
            "SSV Files (*.ssv)",
            "Excel Files (*.xlsx)"
        ]

        onAccepted:
        {
            misc.fileOpenInitialFolder = currentFolder.toString();
            let instance = Utils.createWindow(mainWindow, importAttributesDialog, {}, false);
            Utils.centreWindow(instance);
            instance.open(selectedFile);
        }
    }

    Component
    {
        id: cloneAttributeDialog
        CloneAttributeDialog { document: mainWindow.currentTab?.document ?? null }
    }

    Action
    {
        id: cloneAttributeAction
        text: qsTr("Clone Attribute…")
        enabled: mainWindow.currentTab !== null && !mainWindow.currentTab.document.busy
        onTriggered: { Utils.createWindow(mainWindow, cloneAttributeDialog); }
    }

    function cloneAttribute(attributeName)
    {
        if(!cloneAttributeAction.enabled)
            return;

        Utils.createWindow(mainWindow, cloneAttributeDialog, {sourceAttributeName: attributeName});
    }

    Component
    {
        id: editAttributeDialog
        EditAttributeDialog { document: mainWindow.currentTab?.document ?? null }
    }

    Action
    {
        id: editAttributeAction
        text: qsTr("Edit Attribute…")
        enabled: mainWindow.currentTab !== null && !mainWindow.currentTab.document.busy
        onTriggered: { Utils.createWindow(mainWindow, editAttributeDialog); }
    }

    function editAttribute(targetAttributeName)
    {
        if(!editAttributeAction.enabled)
            return;

        Utils.createWindow(mainWindow, editAttributeDialog, {attributeName: targetAttributeName});
    }

    Component
    {
        id: removeAttributesDialog
        RemoveAttributesDialog { document: mainWindow.currentTab?.document ?? null }
    }

    Action
    {
        id: removeAttributesAction
        text: qsTr("Remove Attributes…")
        enabled: mainWindow.currentTab !== null && !mainWindow.currentTab.document.busy
        onTriggered: { Utils.createWindow(mainWindow, removeAttributesDialog); }
    }

    function removeAttributes(attributeNames)
    {
        if(!removeAttributesAction.enabled)
            return;

        currentTab.document.removeAttributes(attributeNames);
    }

    Action
    {
        id: importAttributesAction
        text: qsTr("Import Attributes From Table…")
        enabled: mainWindow.currentTab !== null && !mainWindow.currentTab.document.busy
        onTriggered:
        {
            if(misc.fileOpenInitialFolder.length > 0)
                importAttributesFileOpenDialog.currentFolder = misc.fileOpenInitialFolder;

            importAttributesFileOpenDialog.open();
        }
    }

    Action
    {
        id: pauseLayoutAction
        icon.name:
        {
            let layoutPauseState = mainWindow.currentTab ? mainWindow.currentTab.document.layoutPauseState : -1;

            switch(layoutPauseState)
            {
            case LayoutPauseState.Paused:          return "media-playback-start";
            case LayoutPauseState.RunningFinished: return "media-playback-stop";
            default:
            case LayoutPauseState.Running:         return "media-playback-pause";
            }
        }

        text: mainWindow.currentTab?.document.layoutPauseState === LayoutPauseState.Paused ?
                  qsTr("&Resume Layout") : qsTr("&Pause Layout")
        shortcut: "Pause"
        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.document.toggleLayout();
        }
    }

    Action
    {
        id: toggleLayoutSettingsAction
        icon.name: "preferences-desktop"
        text: qsTr("Layout Settings…")
        shortcut: "Ctrl+L"
        enabled: mainWindow.currentTab && !mainWindow.currentTab.document.busy

        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.showLayoutSettings();
        }
    }

    Action
    {
        id: exportNodePositionsAction
        icon.name: "document-save"
        text: qsTr("Export To File…")
        enabled: mainWindow.currentTab && !mainWindow.currentTab.document.busy

        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.exportNodePositions();
        }
    }

    Action
    {
        id: importNodePositionsAction
        icon.name: "document-open"
        text: qsTr("Import From File…")
        enabled: mainWindow.currentTab && !mainWindow.currentTab.document.busy

        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.importNodePositions();
        }
    }

    Action
    {
        id: overviewModeAction
        icon.name: "view-fullscreen"
        text: qsTr("&Overview Mode")
        enabled: mainWindow.currentTab ? mainWindow.currentTab.document.canEnterOverviewMode : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.document.switchToOverviewMode();
        }
    }

    Action
    {
        id: resetViewAction
        icon.name: "view-refresh"
        text: qsTr("&Reset View")
        enabled: mainWindow.currentTab ? mainWindow.currentTab.document.canResetView : false
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.document.resetView();
        }
    }

    Action
    {
        id: toggleGraphMetricsAction
        text: qsTr("Show Graph Metrics")
        checkable: true
    }

    Action
    {
        id: toggleEdgeDirectionAction
        text: qsTr("Show Edge Direction")
        checkable: true

        Component.onCompleted:
        {
            toggleEdgeDirectionAction.checked = !(visuals.edgeVisualType === EdgeVisualType.Cylinder);
        }
    }

    Action
    {
        id: addBookmarkAction
        icon.name: "list-add"
        text: qsTr("Add Bookmark…")
        shortcut: "Ctrl+D"
        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy && mainWindow.currentTab.document.numNodesSelected > 0 : false
        onTriggered:
        {
            if(mainWindow.currentTab !== null)
                mainWindow.currentTab.showAddBookmark();
        }
    }

    Component
    {
        id: manageBookmarksDialog
        ManageNamedListDialog
        {
            title: qsTr("Manage Bookmarks")
            model: mainWindow.currentTab ? mainWindow.currentTab.document.bookmarks : []

            onRemove: (names) => { mainWindow.currentTab.document.removeBookmarks(names); }
            onRename: (from, to) => { mainWindow.currentTab.document.renameBookmark(from, to); }
        }
    }

    Action
    {
        id: manageBookmarksAction
        text: qsTr("Manage Bookmarks…")
        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy && mainWindow.currentTab.document.bookmarks.length > 0 : false
        onTriggered: { Utils.createWindow(mainWindow, manageBookmarksDialog); }
    }

    Action
    {
        id: activateAllBookmarksAction
        text: qsTr("Activate All Bookmarks")
        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy && mainWindow.currentTab.document.bookmarks.length > 1 : false
        onTriggered:
        {
            if(mainWindow.currentTab !== null)
                mainWindow.currentTab.gotoAllBookmarks();
        }
    }

    Component
    {
        id: addTemplateDialog
        AddTemplateDialog
        {
            document: mainWindow.currentTab?.document ?? null

            onAccepted: (name, method, transforms, visualisations) =>
            {
                templates.add(name, method, transforms, visualisations);
            }
        }
    }

    Action
    {
        id: addTemplateAction
        icon.name: "list-add"
        text: qsTr("Add Template…")
        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy &&
            (mainWindow.currentTab.document.transforms.length > 0 ||
            mainWindow.currentTab.document.visualisations.length > 0) : false
        onTriggered: { Utils.createWindow(mainWindow, addTemplateDialog); }
    }

    Component
    {
        id: manageTemplatesDialog
        ManageNamedListDialog
        {
            title: qsTr("Manage Templates")
            model: { return templates.namesAsArray(); }

            onRemove: (names) => { templates.remove(names); }
            onRename: (from, to) => { templates.rename(from, to); }
        }
    }

    Action
    {
        id: manageTemplatesAction
        text: qsTr("Manage Templates…")
        enabled: { return templates.namesAsArray().length > 0; }
        onTriggered: { Utils.createWindow(mainWindow, manageTemplatesDialog); }
    }

    ActionGroup
    {
        id: nodeTextDisplay

        Action { id: hideNodeTextAction; text: qsTr("None"); checkable: true; }
        Action { id: showFocusedNodeTextAction; text: qsTr("Focused"); checkable: true; }
        Action { id: showSelectedNodeTextAction; text: qsTr("Selected"); checkable: true; }
        Action { id: showAllNodeTextAction; text: qsTr("All"); checkable: true; }

        Component.onCompleted:
        {
            switch(visuals.showNodeText)
            {
            default:
            case TextState.Off:      nodeTextDisplay.checkedAction = hideNodeTextAction; break;
            case TextState.Focused:  nodeTextDisplay.checkedAction = showFocusedNodeTextAction; break;
            case TextState.Selected: nodeTextDisplay.checkedAction = showSelectedNodeTextAction; break;
            case TextState.All:      nodeTextDisplay.checkedAction = showAllNodeTextAction; break;
            }
        }
    }

    ActionGroup
    {
        id: edgeTextDisplay

        Action { id: hideEdgeTextAction; text: qsTr("None"); checkable: true; }
        Action { id: showSelectedEdgeTextAction; text: qsTr("Selected"); checkable: true; }
        Action { id: showAllEdgeTextAction; text: qsTr("All"); checkable: true; }

        Component.onCompleted:
        {
            switch(visuals.showEdgeText)
            {
            default:
            case TextState.Off:      edgeTextDisplay.checkedAction = hideEdgeTextAction; break;
            case TextState.Selected: edgeTextDisplay.checkedAction = showSelectedEdgeTextAction; break;
            case TextState.All:      edgeTextDisplay.checkedAction = showAllEdgeTextAction; break;
            }
        }
    }

    ActionGroup
    {
        id: projection

        Action
        {
            id: perspecitveProjectionAction
            enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy : false
            text: qsTr("Perspective")
            checkable: true
            onCheckedChanged: (checked) =>
            {
                if(mainWindow.currentTab !== null && checked)
                {
                    mainWindow.currentTab.document.setProjection(Projection.Perspective);
                    mainWindow.updateShadingMode(mainWindow.currentTab.document);
                }
            }
        }

        Action
        {
            id: orthographicProjectionAction
            enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy : false
            text: qsTr("Orthographic")
            checkable: true
            onCheckedChanged: (checked) =>
            {
                if(mainWindow.currentTab !== null && checked)
                {
                    mainWindow.currentTab.document.setProjection(Projection.Orthographic);
                    mainWindow.updateShadingMode(mainWindow.currentTab.document);
                }
            }
        }

        Action
        {
            id: twoDeeProjectionAction
            enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy : false
            text: qsTr("2D")
            checkable: true
            onCheckedChanged: (checked) =>
            {
                if(mainWindow.currentTab !== null && checked)
                {
                    mainWindow.currentTab.document.setProjection(Projection.TwoDee);
                    mainWindow.updateShadingMode(mainWindow.currentTab.document);
                }
            }
        }
    }

    ActionGroup
    {
        id: shading

        Action
        {
            id: smoothShadingAction
            enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy : false
            text: qsTr("Smooth Shading")
            checkable: true
            onCheckedChanged: (checked) =>
            {
                if(mainWindow.currentTab !== null && checked)
                    mainWindow.currentTab.document.setShading(Shading.Smooth);
            }
        }

        Action
        {
            id: flatShadingAction
            enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy : false
            text: qsTr("Flat Shading")
            checkable: true
            onCheckedChanged: (checked) =>
            {
                if(mainWindow.currentTab !== null && checked)
                    mainWindow.currentTab.document.setShading(Shading.Flat);
            }
        }
    }

    Action
    {
        id: showMultiElementIndicatorsAction
        text: qsTr("Show Multi-Element Indicators")
        checkable: true
    }

    Action
    {
        id: showEdgesAction
        text: qsTr("Show Edges")
        checkable: true
    }

    Action
    {
        id: showLoopEdgesAction
        text: qsTr("Show Loop Edges")
        checkable: true
        enabled: showEdgesAction.checked
    }

    Action
    {
        id: testConsoleOutputAction
        text: qsTr("Test Console Output")
        onTriggered: { application.testConsoleOutput(); }
    }

    Action
    {
        id: dumpGraphAction
        text: qsTr("Dump graph to qDebug")
        enabled: application.debugEnabled
        onTriggered: { mainWindow.currentTab?.document.dumpGraph(); }
    }

    Action
    {
        id: dumpCommandStackAction
        text: qsTr("Dump command stack to qDebug")
        enabled: application.debugEnabled
        onTriggered:
        {
            if(mainWindow.currentTab)
                console.log(mainWindow.currentTab.document.commandStackSummary());
        }
    }

    Action
    {
        id: reportScopeTimersAction
        text: qsTr("Report Scope Timers")
        onTriggered: { application.reportScopeTimers(); }
    }

    Action
    {
        id: restartAction
        text: qsTr("Restart")
        onTriggered: { mainWindow.restart(); }
    }

    MessageDialog
    {
        id: commandLineArgumentsMessageDialog
        title: qsTr("Command Line Arguments")
        modality: Qt.ApplicationModal
    }

    Action
    {
        id: showCommandLineArgumentsAction
        text: qsTr("Show Command Line Arguments")
        onTriggered:
        {
            commandLineArgumentsMessageDialog.text = "Arguments:\n\n" +
                JSON.stringify(mainWindow._processedArguments, null, 4);

            commandLineArgumentsMessageDialog.open();
        }
    }

    Action
    {
        id: showEnvironmentAction
        text: qsTr("Show Environment")
        onTriggered: { Utils.createWindow(mainWindow, environmentDialog); }
    }

    Action
    {
        id: showOpenGLInfoAction
        text: qsTr("Show OpenGL Info")
        onTriggered: { Utils.createWindow(mainWindow, openGLInfoDialog); }
    }

    Action
    {
        id: showPaletteAction
        text: qsTr("Show Palette")
        onTriggered: { Utils.createWindow(mainWindow, showPaletteDialog); }
    }

    Action
    {
        id: testCommandAction
        text: qsTr("Test Command")
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.document.startTestCommand();
        }
    }

    Action
    {
        id: testInfiniteParseAction
        text: qsTr("Test Infinite Parse")
        onTriggered:
        {
            let infiniteParseUrl = NativeUtils.urlForFileName(application.resourceFile(
                "debug/infiniteParse.graphia"));

            if(NativeUtils.fileUrlExists(infiniteParseUrl))
                mainWindow.openUrl(infiniteParseUrl, true);
        }
    }

    Action
    {
        id: saveImageAction
        icon.name: "camera-photo"
        text: qsTr("Save As Image…")
        enabled: mainWindow.currentTab && !mainWindow.currentTab.document.busy
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.screenshot();
        }
    }

    Action
    {
        id: toggleFpsMeterAction
        text: qsTr("Show FPS Meter")
        checkable: true
    }

    Action
    {
        id: toggleGlyphmapSaveAction
        text: qsTr("Save Glyphmaps on Regeneration")
        checkable: true
    }

    Action
    {
        id: togglePluginMinimiseAction
        shortcut: "Ctrl+M"
        icon.name: mainWindow.currentTab?.pluginMinimised ? "go-top" : "go-bottom"
        text: mainWindow.currentTab ? Utils.format(mainWindow.currentTab.pluginMinimised ? qsTr("Restore {0}") : qsTr("Minimise {0}"),
            mainWindow.currentTab.document.pluginDisplayName) : ""
        enabled: mainWindow.currentTab && mainWindow.currentTab.document.hasPluginUI && !mainWindow.currentTab.pluginPoppedOut

        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.toggleMinimise();
        }
    }

    Shortcut
    {
        enabled: mainWindow.currentTab && !mainWindow.currentTab.panelVisible
        sequence: "Esc"
        onActivated:
        {
            if(mainWindow.currentTab.document.busy)
                return;

            if(mainWindow.currentTab.document.canEnterOverviewMode)
                overviewModeAction.trigger();
            else if(mainWindow.currentTab.document.canResetView)
                resetViewAction.trigger();
            else if(mainWindow.currentTab.document.hasPluginUI && !mainWindow.currentTab.pluginPoppedOut)
                togglePluginMinimiseAction.trigger();
       }
    }

    Action
    {
        id: togglePluginWindowAction
        icon.name: "preferences-system-windows"
        text: mainWindow.currentTab ? Utils.format(qsTr("Display {0} In Separate &Window"), mainWindow.currentTab.document.pluginDisplayName) : ""
        checkable: true
        checked: mainWindow.currentTab && mainWindow.currentTab.pluginPoppedOut
        enabled: mainWindow.currentTab && mainWindow.currentTab.document.hasPluginUI && !mainWindow._anyTabsBusy && Qt.platform.os !== "wasm"
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.togglePop();
        }
    }

    Action
    {
        id: showProvenanceLogAction
        text: qsTr("Show Provenance Log…")
        enabled: mainWindow.currentTab !== null && !mainWindow.currentTab.document.busy
        onTriggered: { Utils.createWindow(mainWindow, provenanceLogDialog); }
    }

    Action
    {
        id: aboutPluginsAction
        // Don't ask...
        text: Qt.platform.os === "osx" ? qsTr("Plugins…") : qsTr("About Plugins…")
        onTriggered:
        {
            Utils.createWindow(mainWindow, aboutPluginsDialog, {pluginDetails: application.pluginDetailsModel()});
        }
    }

    Action
    {
        id: aboutAction
        text: Utils.format(qsTr("About {0}…"), application.name)
        onTriggered: { Utils.createWindow(mainWindow, aboutDialog); }
    }

    Action
    {
        id: aboutQtAction
        text: Qt.platform.os === "osx" ? qsTr("Qt…") : qsTr("About Qt…")
        onTriggered: (source) => // qmllint disable signal-handler-parameters
        {
            // For some reason calling aboutQt prevents the
            // menu from closing, so do it in advance
            if(source instanceof MenuItem)
                (source as MenuItem).menu.dismiss();

            application.aboutQt();
        }
    }

    Action
    {
        id: checkForUpdatesAction
        enabled: !newUpdate.visible

        text: qsTr("Check For Updates")

        property bool active: false

        onTriggered:
        {
            active = true;
            application.checkForUpdates();
            newUpdate.visible = false;
        }
    }

    Action
    {
        id: showLatestChangesAction
        enabled: changeLog.available

        text: qsTr("Latest Changes…")

        onTriggered: { Utils.createWindow(mainWindow, latestChangesDialog); }
    }

    Action
    {
        id: copyImageToClipboardAction
        text: qsTr("Copy Viewport To Clipboard")
        shortcut: "Ctrl+C"
        enabled: mainWindow.currentTab
        onTriggered:
        {
            if(mainWindow.currentTab)
                mainWindow.currentTab.copyImageToClipboard();
        }
    }

    Action
    {
        id: onlineHelpAction
        text: qsTr("Online Help")
        shortcut: "F1"
        onTriggered: { Qt.openUrlExternally(NativeUtils.redirectUrl("help")); }
    }

    Action
    {
        id: exampleDataSetsAction
        text: qsTr("Example Datasets")
        onTriggered: { Qt.openUrlExternally(NativeUtils.redirectUrl("example_datasets")); }
    }

    property bool debugMenuUnhidden: false

    menuBar: MenuBar
    {
        id: mainMenuBar

        visible: !tracking.visible
        Component.onCompleted: { MenuUtils.bindShortcutColorsWhenShown(this); }

        Menu
        {
            id: fileMenu
            title: qsTr("&File")
            Component.onCompleted: { MenuUtils.fitToItems(this); }
            MenuItem { action: fileOpenAction }
            MenuItem { action: fileOpenInTabAction }
            MenuItem { action: urlOpenAction }
            Menu
            {
                id: recentFileMenu
                title: qsTr("&Recent Files")
                Component.onCompleted:
                {
                    MenuUtils.fitToItems(this);
                    MenuUtils.showMenuItemWhen(fileMenu, this, () => Qt.platform.os !== "wasm");
                }

                Instantiator
                {
                    model: mainWindow.recentFiles
                    delegate: MenuItem
                    {
                        required property string modelData

                        text: NativeUtils.fileNameForUrl(modelData)
                        onTriggered:
                        {
                            mainWindow.openUrl(NativeUtils.urlForFileName(text), true);
                        }
                    }
                    onObjectAdded: (index, object) => { MenuUtils.insertItemInto(recentFileMenu, index, object); }
                    onObjectRemoved: (index, object) => { recentFileMenu.removeItem(object); }
                }
            }
            MenuSeparator {}
            MenuItem
            {
                action: fileSaveAction
                Component.onCompleted: { MenuUtils.showMenuItemWhen(fileMenu, this, () => Qt.platform.os !== "wasm"); }
            }
            MenuItem { action: fileSaveAsAction }
            MenuItem { action: saveImageAction }
            MenuSeparator {}
            MenuItem { action: closeTabAction }
            MenuItem { action: closeAllTabsAction }
            MenuSeparator {}
            MenuItem { action: quitAction }
        }
        Menu
        {
            id: editMenu
            title: qsTr("&Edit")
            Component.onCompleted: { MenuUtils.fitToItems(this); }
            MenuItem { action: undoAction }
            MenuItem { action: redoAction }
            MenuSeparator {}
            MenuItem { action: deleteAction }
            MenuSeparator {}
            MenuItem { action: selectAllAction }
            MenuItem { action: selectAllVisibleAction }
            MenuItem { action: selectNoneAction }
            MenuItem { action: invertSelectionAction }
            MenuItem
            {
                action: selectSourcesAction
                Component.onCompleted: { MenuUtils.showMenuItemWhen(editMenu, this, () => selectSourcesAction.enabled); }
            }
            MenuItem
            {
                action: selectTargetsAction
                Component.onCompleted: { MenuUtils.showMenuItemWhen(editMenu, this, () => selectTargetsAction.enabled); }
            }
            MenuItem { action: selectNeighboursAction }
            Menu
            {
                id: sharedValuesMenu
                title: qsTr("Select Shared Values of Selection")
                enabled: mainWindow.currentTab !== null && !mainWindow.currentTab.document.nodeSelectionEmpty &&
                    mainWindow.currentTab.numAttributesWithSharedValues > 0
                Component.onCompleted: { MenuUtils.fitToItems(this); }

                Instantiator
                {
                    model: mainWindow.currentTab?.sharedValuesAttributeNames ?? []
                    MenuItem
                    {
                        required property string modelData

                        text: mainWindow.currentTab?.document.attributeDisplayName(modelData)
                        onTriggered: { mainWindow.currentTab?.selectBySharedAttributeValue(modelData); }
                    }
                    onObjectAdded: (index, object) => { MenuUtils.insertItemInto(sharedValuesMenu, index, object); }
                    onObjectRemoved: (index, object) => { sharedValuesMenu.removeItem(object); }
                }
            }
            MenuItem { action: repeatLastSelectionAction }
            MenuSeparator {}
            MenuItem { action: findAction }
            MenuItem { action: advancedFindAction }
            MenuItem { action: findByAttributeAction }
            MenuItem
            {
                action: mainWindow.currentTab ? mainWindow.currentTab.previousAction : null
                Component.onCompleted: { MenuUtils.showMenuItemWhen(editMenu, this, () => mainWindow.currentTab !== null); }
            }
            MenuItem
            {
                action: mainWindow.currentTab ? mainWindow.currentTab.nextAction : null
                Component.onCompleted: { MenuUtils.showMenuItemWhen(editMenu, this, () => mainWindow.currentTab !== null); }
            }
            MenuSeparator {}
            MenuItem { action: prevComponentAction }
            MenuItem { action: nextComponentAction }
            MenuSeparator {}
            MenuItem { action: optionsAction }
        }
        Menu
        {
            id: viewMenu
            title: qsTr("&View")
            Component.onCompleted: { MenuUtils.fitToItems(this); }
            MenuItem { action: overviewModeAction }
            MenuItem { action: resetViewAction }
            MenuItem
            {
                action: togglePluginWindowAction
                Component.onCompleted:
                {
                    MenuUtils.showMenuItemWhen(viewMenu, this, () => mainWindow.currentTab !== null &&
                        mainWindow.currentTab.document.hasPluginUI && Qt.platform.os !== "wasm");
                }
            }
            MenuItem
            {
                action: togglePluginMinimiseAction
                Component.onCompleted:
                {
                    MenuUtils.showMenuItemWhen(viewMenu, this, () => mainWindow.currentTab !== null &&
                        mainWindow.currentTab.document.hasPluginUI);
                }
            }
            MenuSeparator {}
            MenuItem { action: toggleGraphMetricsAction }
            Menu
            {
                title: qsTr("Show Node Text")
                Component.onCompleted: { MenuUtils.fitToItems(this); }
                MenuItem { action: hideNodeTextAction }
                MenuItem { action: showFocusedNodeTextAction }
                MenuItem { action: showSelectedNodeTextAction }
                MenuItem { action: showAllNodeTextAction }
            }
            Menu
            {
                id: edgeTextMenu
                title: qsTr("Show Edge Text")
                Component.onCompleted: { MenuUtils.fitToItems(this); }

                property bool _showWarning: mainWindow.currentTab !== null &&
                    !mainWindow.currentTab.document.hasValidEdgeTextVisualisation &&
                    visuals.showEdgeText !== TextState.Off

                MenuItem
                {
                    enabled: false
                    text: qsTr("⚠ Visualisation Required For Edge Text")
                    Component.onCompleted: { MenuUtils.showMenuItemWhen(edgeTextMenu, this, () => edgeTextMenu._showWarning); }
                }

                MenuSeparator
                {
                    Component.onCompleted: { MenuUtils.showMenuItemWhen(edgeTextMenu, this, () => edgeTextMenu._showWarning); }
                }

                MenuItem { action: hideEdgeTextAction }
                MenuItem { action: showSelectedEdgeTextAction }
                MenuItem { action: showAllEdgeTextAction }
            }
            MenuItem
            {
                action: toggleEdgeDirectionAction
                Component.onCompleted:
                {
                    MenuUtils.showMenuItemWhen(viewMenu, this, () => mainWindow.currentTab !== null &&
                        mainWindow.currentTab.document.directed);
                }
            }
            MenuItem { action: showMultiElementIndicatorsAction }
            MenuItem { action: showEdgesAction }
            MenuItem { action: showLoopEdgesAction }
            MenuSeparator {}
            MenuItem { action: perspecitveProjectionAction }
            MenuItem { action: orthographicProjectionAction }
            MenuItem { action: twoDeeProjectionAction }
            MenuSeparator {}
            MenuItem { action: smoothShadingAction }
            MenuItem { action: flatShadingAction }
            MenuSeparator {}
            MenuItem { action: copyImageToClipboardAction }
        }
        Menu
        {
            title: qsTr("&Layout")
            Component.onCompleted: { MenuUtils.fitToItems(this); }
            MenuItem { action: pauseLayoutAction }
            MenuItem { action: toggleLayoutSettingsAction }
            MenuItem { action: exportNodePositionsAction }
            MenuItem { action: importNodePositionsAction }
        }
        Menu
        {
            title: qsTr("T&ools")
            Component.onCompleted: { MenuUtils.fitToItems(this); }
            MenuItem { action: enrichmentAction }
            MenuItem { action: searchWebAction }
            MenuSeparator {}
            MenuItem { action: cloneAttributeAction }
            MenuItem { action: editAttributeAction }
            MenuItem { action: removeAttributesAction }
            MenuItem { action: importAttributesAction }
            MenuSeparator {}
            MenuItem { action: showProvenanceLogAction }
        }
        Menu
        {
            id: bookmarksMenu

            title: qsTr("&Bookmarks")
            Component.onCompleted: { MenuUtils.fitToItems(this); }
            MenuItem { action: addBookmarkAction }
            MenuItem { action: manageBookmarksAction }
            MenuSeparator
            {
                Component.onCompleted:
                {
                    MenuUtils.showMenuItemWhen(bookmarksMenu, this, () => mainWindow.currentTab !== null &&
                        mainWindow.currentTab.document.bookmarks.length > 0);
                }
            }

            MenuItem
            {
                action: activateAllBookmarksAction
                Component.onCompleted:
                {
                    MenuUtils.showMenuItemWhen(bookmarksMenu, this, () => mainWindow.currentTab !== null &&
                        mainWindow.currentTab.document.bookmarks.length !== 1);
                }
            }

            Instantiator
            {
                model: mainWindow.currentTab ? mainWindow.currentTab.document.bookmarks : []
                delegate: MenuItem
                {
                    id: bookmarkMenuItem

                    required property int index
                    required property string modelData

                    // The Action is used so that a shortcut can be assigned; this is
                    // functionality that isn't (necessarily) available in a plain MenuItem
                    action: Action
                    {
                        enabled: mainWindow.currentTab ? !mainWindow.currentTab.document.busy : false
                        text: bookmarkMenuItem.modelData

                        shortcut:
                        {
                            if(bookmarkMenuItem.index >= 0 && bookmarkMenuItem.index < 9)
                                return "Ctrl+" + (bookmarkMenuItem.index + 1);
                            else if(bookmarkMenuItem.index === 9)
                                return "Ctrl+0";

                            return "";
                        }

                        onTriggered: (source) => // qmllint disable signal-handler-parameters
                        {
                            if(source instanceof MenuItem)
                                (source as MenuItem).menu.dismiss();

                            mainWindow.currentTab.gotoBookmark(bookmarkMenuItem.text);
                        }
                    }
                }

                onObjectAdded: (index, object) => { MenuUtils.insertItemInto(bookmarksMenu, 4/* first menu items */ + index, object); }
                onObjectRemoved: (index, object) => { bookmarksMenu.removeItem(object); }
            }
        }

        Menu
        {
            id: templatesMenu

            title: qsTr("T&emplates")
            Component.onCompleted: { MenuUtils.fitToItems(this); }
            MenuItem { action: addTemplateAction }
            MenuItem { action: manageTemplatesAction }
            MenuSeparator
            {
                Component.onCompleted: { MenuUtils.showMenuItemWhen(templatesMenu, this, () => templates.namesAsArray().length > 0); }
            }

            Instantiator
            {
                id: templatesInstantiator
                model: { return templates.namesAsArray(); }

                delegate: MenuItem
                {
                    id: templateMenuItem

                    required property int index

                    text: templatesInstantiator.model[index]

                    enabled:
                    {
                        if(!mainWindow.currentTab || mainWindow.currentTab.document.busy)
                            return false;

                        let template = templates.templateFor(text);
                        if(!template)
                            return false;

                        return mainWindow.currentTab.document.graphTransformsAreValid(template.transforms) &&
                            mainWindow.currentTab.document.visualisationsAreValid(template.visualisations);
                    }

                    onTriggered: { mainWindow.currentTab.applyTemplate(templateMenuItem.text); }
                }

                onObjectAdded: (index, object) => { MenuUtils.insertItemInto(templatesMenu, 3/* first menu items */ + index, object); }
                onObjectRemoved: (index, object) => { templatesMenu.removeItem(object); }
            }
        }

        Menu
        {
            id: pluginMenu0
            enabled: mainWindow.currentTab && !mainWindow.currentTab.document.busy
            Component.onCompleted:
            {
                MenuUtils.fitToItems(this);
                MenuUtils.showMenuItemWhen(mainMenuBar, this, () => pluginMenu0.count > 0);
            }
        }
        Menu
        {
            id: pluginMenu1
            enabled: mainWindow.currentTab && !mainWindow.currentTab.document.busy
            Component.onCompleted:
            {
                MenuUtils.fitToItems(this);
                MenuUtils.showMenuItemWhen(mainMenuBar, this, () => pluginMenu1.count > 0);
            }
        }
        Menu
        {
            id: pluginMenu2
            enabled: mainWindow.currentTab && !mainWindow.currentTab.document.busy
            Component.onCompleted:
            {
                MenuUtils.fitToItems(this);
                MenuUtils.showMenuItemWhen(mainMenuBar, this, () => pluginMenu2.count > 0);
            }
        }
        Menu
        {
            id: pluginMenu3
            enabled: mainWindow.currentTab && !mainWindow.currentTab.document.busy
            Component.onCompleted:
            {
                MenuUtils.fitToItems(this);
                MenuUtils.showMenuItemWhen(mainMenuBar, this, () => pluginMenu3.count > 0);
            }
        }
        Menu
        {
            id: pluginMenu4
            enabled: mainWindow.currentTab && !mainWindow.currentTab.document.busy
            Component.onCompleted:
            {
                MenuUtils.fitToItems(this);
                MenuUtils.showMenuItemWhen(mainMenuBar, this, () => pluginMenu4.count > 0);
            }
        }

        Menu
        {
            title: qsTr("&Debug")
            Component.onCompleted:
            {
                MenuUtils.fitToItems(this);
                MenuUtils.showMenuItemWhen(mainMenuBar, this, () => application.debugEnabled || mainWindow.debugMenuUnhidden);
            }

            Menu
            {
                id: crashMenu
                title: qsTr("&Crash")
                Component.onCompleted: { MenuUtils.fitToItems(this); }
                MenuItem
                {
                    text: qsTr("Null Pointer Deference");
                    onTriggered: { application.crash(CrashType.NullPtrDereference); }
                }
                MenuItem
                {
                    text: qsTr("C++ Exception");
                    onTriggered: { application.crash(CrashType.CppException); }
                }
                MenuItem
                {
                    text: qsTr("std::exception");
                    onTriggered: { application.crash(CrashType.StdException); }
                }
                MenuItem
                {
                    text: qsTr("Fatal Error");
                    onTriggered: { application.crash(CrashType.FatalError); }
                }
                MenuItem
                {
                    text: qsTr("Infinite Loop");
                    onTriggered: { application.crash(CrashType.InfiniteLoop); }
                }
                MenuItem
                {
                    text: qsTr("Deadlock");
                    onTriggered: { application.crash(CrashType.Deadlock); }
                }
                MenuItem
                {
                    text: qsTr("Hitch");
                    onTriggered: { application.crash(CrashType.Hitch); }
                }
                MenuItem
                {
                    Component.onCompleted: { MenuUtils.showMenuItemWhen(crashMenu, this, () => Qt.platform.os === "windows"); }
                    text: qsTr("Windows Exception");
                    onTriggered: { application.crash(CrashType.Win32Exception); }
                }
                MenuItem
                {
                    Component.onCompleted: { MenuUtils.showMenuItemWhen(crashMenu, this, () => Qt.platform.os === "windows"); }
                    text: qsTr("Windows Exception Non-Continuable");
                    onTriggered: { application.crash(CrashType.Win32ExceptionNonContinuable); }
                }
                MenuItem
                {
                    text: qsTr("Silent Submit");
                    onTriggered: { application.crash(CrashType.SilentSubmit); }
                }
            }
            MenuItem { action: testConsoleOutputAction }
            MenuItem { action: dumpGraphAction }
            MenuItem { action: dumpCommandStackAction }
            MenuItem { action: toggleFpsMeterAction }
            MenuItem { action: toggleGlyphmapSaveAction }
            MenuItem { action: reportScopeTimersAction }
            MenuItem { action: showCommandLineArgumentsAction }
            MenuItem { action: showEnvironmentAction }
            MenuItem { action: showOpenGLInfoAction }
            MenuItem { action: showPaletteAction }
            MenuItem { action: testCommandAction }
            MenuItem { action: testInfiniteParseAction }
            MenuItem { action: restartAction }
        }

        Menu
        {
            id: helpMenu
            title: qsTr("&Help")
            Component.onCompleted: { MenuUtils.fitToItems(this); }

            MenuItem { action: onlineHelpAction }
            MenuItem { action: exampleDataSetsAction }

            MenuItem
            {
                text: qsTr("Show Tutorial…")
                onTriggered:
                {
                    let exampleFileUrl = NativeUtils.urlForFileName(application.resourceFile(
                        "examples/Tutorial.graphia"));

                    if(NativeUtils.fileUrlExists(exampleFileUrl))
                    {
                        let tutorialAlreadyOpen = tabBar.findAndActivateTab(exampleFileUrl);
                        mainWindow.openUrl(exampleFileUrl, !tutorialAlreadyOpen);
                    }
                }
            }

            MenuSeparator {}
            MenuItem { action: aboutAction }
            MenuItem { action: aboutPluginsAction }
            MenuItem { action: aboutQtAction }

            MenuSeparator
            {
                Component.onCompleted: { MenuUtils.showMenuItemWhen(helpMenu, this, () => Qt.platform.os !== "wasm"); }
            }
            MenuItem
            {
                action: checkForUpdatesAction
                Component.onCompleted: { MenuUtils.showMenuItemWhen(helpMenu, this, () => Qt.platform.os !== "wasm"); }
            }
            MenuItem
            {
                action: showLatestChangesAction
                Component.onCompleted: { MenuUtils.showMenuItemWhen(helpMenu, this, () => Qt.platform.os !== "wasm"); }
            }
        }
    }

    function clearPluginMenus()
    {
        if(currentTab !== null)
        {
            MenuUtils.clear(currentTab.pluginMenu0);
            MenuUtils.clear(currentTab.pluginMenu1);
            MenuUtils.clear(currentTab.pluginMenu2);
            MenuUtils.clear(currentTab.pluginMenu3);
            MenuUtils.clear(currentTab.pluginMenu4);
        }

        MenuUtils.clear(pluginMenu0);
        MenuUtils.clear(pluginMenu1);
        MenuUtils.clear(pluginMenu2);
        MenuUtils.clear(pluginMenu3);
        MenuUtils.clear(pluginMenu4);
    }

    function updatePluginMenu(index, menu)
    {
        MenuUtils.clear(menu);

        if(currentTab !== null)
            currentTab.createPluginMenu(index, menu);
    }

    function updatePluginMenus()
    {
        clearPluginMenus();

        if(currentTab !== null && currentTab.pluginPoppedOut)
        {
            updatePluginMenu(0, currentTab.pluginMenu0);
            updatePluginMenu(1, currentTab.pluginMenu1);
            updatePluginMenu(2, currentTab.pluginMenu2);
            updatePluginMenu(3, currentTab.pluginMenu3);
            updatePluginMenu(4, currentTab.pluginMenu4);
        }
        else
        {
            updatePluginMenu(0, pluginMenu0);
            updatePluginMenu(1, pluginMenu1);
            updatePluginMenu(2, pluginMenu2);
            updatePluginMenu(3, pluginMenu3);
            updatePluginMenu(4, pluginMenu4);
        }
    }

    function updateShadingMode(document)
    {
        switch(document.shading())
        {
        default:
        case Shading.Smooth:    shading.checkedAction = smoothShadingAction; break;
        case Shading.Flat:      shading.checkedAction = flatShadingAction; break;
        }
    }

    function onDocumentShown(document)
    {
        if(enrichmentResultsInstance)
            enrichmentResultsInstance.models = document.enrichmentTableModels;

        switch(document.projection())
        {
        default:
        case Projection.Perspective:    projection.checkedAction = perspecitveProjectionAction; break;
        case Projection.Orthographic:   projection.checkedAction = orthographicProjectionAction; break;
        case Projection.TwoDee:         projection.checkedAction = twoDeeProjectionAction; break;
        }

        updateShadingMode(document);
    }

    onCurrentTabChanged:
    {
        updatePluginMenus();

        if(currentTab !== null)
            onDocumentShown(currentTab.document);
    }

    function writeTableModelToFile(model, fileName, type, columnNames)
    {
        if(!currentTab)
            return;

        currentTab.document.writeTableModelToFile(model, fileName, type, columnNames);
    }

    function copyTableModelColumnToClipboard(model, column, rows)
    {
        if(!currentTab)
            return;

        currentTab.document.copyTableModelColumnToClipboard(model, column, rows);
    }

    Component
    {
        id: enrichmentResults
        EnrichmentResults
        {
            document: mainWindow.currentTab?.document ?? null

            onShowWizard: { Utils.createWindow(mainWindow, enrichmentWizard); }
            onRemoveResults: (index) => { mainWindow.currentTab.document.removeEnrichmentResults(index); }
        }
    }

    property EnrichmentResults enrichmentResultsInstance: null
    function showEnrichmentResults()
    {
        enrichmentResultsInstance = Utils.createWindow(mainWindow, enrichmentResults,
            {models: currentTab.document.enrichmentTableModels});
    }

    Component
    {
        id: enrichmentWizard
        EnrichmentWizard
        {
            document: mainWindow.currentTab?.document ?? null
            onAccepted:
            {
                if(mainWindow.currentTab !== null)
                    mainWindow.currentTab.document.performEnrichment(selectedAttributeGroupA, selectedAttributeGroupB);

                this.reset();
            }
        }
    }

    Connections
    {
        target: mainWindow.currentTab

        function onPluginLoadComplete() { mainWindow.updatePluginMenus(); }
        function onPluginPoppedOutChanged() { mainWindow.updatePluginMenus(); }
    }

    Connections
    {
        target: mainWindow.currentTab && mainWindow.currentTab.document

        function onEnrichmentTableModelsChanged()
        {
            if(mainWindow.enrichmentResultsInstance)
                mainWindow.enrichmentResultsInstance.models = mainWindow.currentTab.document.enrichmentTableModels;
        }

        function onEnrichmentAnalysisComplete() { mainWindow.showEnrichmentResults(); }

        // Plugin menus may reference attributes, so regenerate menus when these change
        function onAttributesChanged() { mainWindow.updatePluginMenus(); }
    }

    header: ToolBar
    {
        id: mainToolBar
        topPadding: Constants.padding
        bottomPadding: Constants.padding

        visible: !tracking.visible

        RowLayout
        {
            anchors.fill: parent

            ToolBarButton { action: fileOpenAction }
            ToolBarButton { action: fileOpenInTabAction }
            ToolBarButton { action: fileSaveAction }
            ToolBarSeparator {}
            ToolBarButton
            {
                id: pauseLayoutButton
                action: pauseLayoutAction
                text: ""
            }
            ToolBarButton { action: toggleLayoutSettingsAction }
            ToolBarSeparator {}
            ToolBarButton { action: deleteAction }
            ToolBarButton { action: findAction }
            ToolBarButton { action: findByAttributeAction }
            ToolBarButton { action: undoAction }
            ToolBarButton { action: redoAction }
            ToolBarSeparator {}
            ToolBarButton { action: resetViewAction }
            ToolBarButton { action: optionsAction }

            Item { Layout.fillWidth: true }

            // This is only displayed if the user is checking for updates manually
            RowLayout
            {
                id: updateProgressIndicator
                visible: checkForUpdatesAction.active

                Text
                {
                    text: application.updateDownloadProgress >= 0 ?
                        qsTr("Downloading Update:") : qsTr("Checking For Update:")
                }

                ProgressBar
                {
                    visible: parent.visible
                    indeterminate: application.updateDownloadProgress < 0
                    value: !indeterminate ? application.updateDownloadProgress / 100.0 : 0.0
                }
            }

            NewUpdate
            {
                id: newUpdate
                visible: false

                onRestartClicked: { mainWindow.restart(); }
            }
        }
    }

    DropArea
    {
        anchors.fill: parent
        onDropped: (drop) =>
        {
            let droppedArguments = [];

            if(drop.hasText && drop.text.length > 0)
            {
                let text = drop.text.trim();
                text = NativeUtils.urlIsValid(text) ? Qt.resolvedUrl(text) : text;
                droppedArguments.push(text);
            }

            if(drop.hasUrls)
            {
                let resolvedUrls = drop.urls.map(url => Qt.resolvedUrl(url));
                droppedArguments.push(...resolvedUrls);
            }

            // Remove duplicates
            droppedArguments = [...new Set(droppedArguments)];

            mainWindow.processArguments(droppedArguments);
        }

        Component
        {
            id: tabButtonComponent

            TabBarButton
            {
                showCloseButton: true
                property TabUI tab: null

                onCloseButtonClicked:
                {
                    let index = tabBar.findTabIndex(tab);
                    if(index >= 0)
                        tabBar.closeTab(index);
                }
            }
        }

        Component
        {
            id: tabComponent

            TabUI
            {
                // qmllint disable id-shadows-member
                onLoadComplete: (url, success) =>
                {
                    if(success)
                    {
                        mainWindow.processOnePendingArgument();

                        if(application.isResourceFileUrl(url) &&
                            NativeUtils.baseFileNameForUrlNoExtension(url) === "Tutorial")
                        {
                            // Mild hack: if it looks like the tutorial file,
                            // it probably is, so start the tutorial
                            startTutorial();
                        }
                        else if(!application.downloaded(url) && Qt.platform.os !== "wasm")
                            mainWindow.addToRecentFiles(url);

                        if(mainWindow.currentTab !== null)
                            mainWindow.onDocumentShown(mainWindow.currentTab.document);
                    }
                    else
                    {
                        tabBar.onLoadFailure(tabBar.findTabIndex(this), url);
                        onLoadFailure();
                    }
                }
                // qmllint enable id-shadows-member

                property var onLoadFailure: function()
                {
                    // Remove the tab that was created but won't be used
                    tabBar.removeTab(tabBar.findTabIndex(this));
                }
            }
        }

        ColumnLayout
        {
            anchors.fill: parent
            spacing: 0

            visible: !tracking.visible

            TabBar
            {
                id: tabBar

                Layout.topMargin: 4
                visible: count > 1

                onCountChanged:
                {
                    if(count === 0)
                        mainWindow.lastTabClosed();
                }

                function insertTabAtIndex(index)
                {
                    let tab = tabComponent.createObject(null, {"mainWindow": mainWindow});
                    tabLayout.insert(index, tab);

                    let button = tabButtonComponent.createObject(tabBar, {"tab": tab}) as TabBarButton;
                    tabBar.insertItem(index, button);
                    tabBar.currentIndex = index;

                    // Make the tab title match the document title
                    button.text = Qt.binding(() => tab.title);

                    return tab;
                }

                function removeTab(index)
                {
                    if(index >= tabBar.count)
                    {
                        console.log("removeTab called with out of range index: " + index);
                        return;
                    }

                    tabBar.removeItem(tabBar.itemAt(index));
                    let tab = tabLayout.get(index) as TabUI;
                    tabLayout.remove(index);

                    // callLater avoids some "hitchiness"
                    Qt.callLater(tab.destroy);
                }

                function createTab(onCreateFunction)
                {
                    let tab = insertTabAtIndex(tabBar.count);

                    onCreateFunction?.();

                    return tab;
                }

                function replaceTab(onReplaceFunction)
                {
                    let oldIndex = tabBar.currentIndex;

                    removeTab(oldIndex);
                    let tab = insertTabAtIndex(oldIndex);

                    if(onReplaceFunction !== "undefined")
                        onReplaceFunction();

                    return tab;
                }

                // This is called if the file can't be opened immediately, or
                // if the load has been attempted but it failed later
                function onLoadFailure(index, url)
                {
                    let tab = tabLayout.get(index) as TabUI;

                    let loadWasCancelled = tab.document.commandIsCancelling;
                    if(!loadWasCancelled)
                    {
                        if(tab.document.failureReason.length > 0)
                        {
                            errorOpeningFileMessageDialog.text = Utils.format(
                                qsTr("{0} could not be opened:\n\n{1}"),
                                mainWindow.userTextForUrl(url), tab.document.failureReason);
                        }
                        else
                        {
                            errorOpeningFileMessageDialog.text = Utils.format(
                                qsTr("{0} could not be opened due to an unspecified error."),
                                mainWindow.userTextForUrl(url));
                        }

                        errorOpeningFileMessageDialog.open();
                    }
                }

                function openInCurrentTab(url, type, pluginName, parameters)
                {
                    let tab = mainWindow.currentTab;
                    tab.application = application;
                    tab.openUrl(url, type, pluginName, parameters);
                }

                function closeTab(index, onCloseFunction = () => removeTab(index))
                {
                    if(index < 0 || index >= tabBar.count)
                    {
                        console.log("closeTab called with out of range index: " + index);
                        return false;
                    }

                    tabBar.currentIndex = index;
                    let tab = tabLayout.get(index) as TabUI;

                    // If we're currently busy, cancel and wait before closing
                    if(tab.document.commandInProgress)
                    {
                        if(!tab.document.loadComplete)
                        {
                            tab.onLoadFailure = onCloseFunction;

                            // Still loading, cancel it
                            tab.document.cancelCommand();
                        }
                        else
                        {
                            let closeTabFunction = () =>
                            {
                                tab.commandComplete.disconnect(closeTabFunction);

                                // Invoke the close again, now that the command is cancelled
                                tabBar.closeTab(index, onCloseFunction);
                            };

                            tab.commandComplete.connect(closeTabFunction);

                            if(tab.document.commandIsCancellable)
                                tab.document.cancelCommand();
                        }
                    }
                    else
                        tab.confirmSave(onCloseFunction);
                }

                function findTabIndex(tab)
                {
                    for(let index = 0; index < count; index++)
                    {
                        if(tabLayout.get(index) === tab)
                            return index;
                    }

                    return -1;
                }

                function findAndActivateTab(url)
                {
                    for(let index = 0; index < count; index++)
                    {
                        let tab = tabLayout.get(index) as TabUI;
                        if(tab.url === url)
                        {
                            currentIndex = index;
                            return true;
                        }
                    }

                    return false;
                }
            }

            Rectangle
            {
                Layout.fillWidth: true
                visible: tabBar.count > 1

                implicitHeight: 1
                color: ControlColors.mid
            }

            StackLayout
            {
                id: stackLayout

                Layout.fillWidth: true
                Layout.fillHeight: true

                currentIndex: tabBar.currentIndex

                Repeater { model: ObjectModel { id: tabLayout } }
            }
        }
    }

    signal lastTabClosed()

    footer: ToolBar
    {
        visible: !tracking.visible
        topPadding: 3
        bottomPadding: 2

        RowLayout
        {
            id: toolbarLayout
            anchors.fill: parent

            // Status
            Label
            {
                Layout.fillWidth: true
                elide: Text.ElideRight
                wrapMode: Text.NoWrap
                textFormat: Text.PlainText
                text: mainWindow.currentTab ? mainWindow.currentTab.document.status : ""
            }

            // Hack to force the RowLayout implicitHeight to be the maximum of its children
            Item
            {
                implicitHeight:
                {
                    let maxHeight = 0;
                    for(const child of toolbarLayout.children)
                    {
                        if(child === this)
                            continue;

                        maxHeight = Math.max(maxHeight, child.height);
                    }

                    return  maxHeight;
                }
            }

            // Progress
            Label
            {
                text: mainWindow.currentTab?.document.significantCommandInProgress ? mainWindow.currentTab.document.commandVerb : ""
            }

            ProgressBar
            {
                id: progressBar
                value: mainWindow.currentTab?.document.commandProgress >= 0.0 ? mainWindow.currentTab.document.commandProgress / 100.0 : 0.0
                visible: mainWindow.currentTab ? mainWindow.currentTab.document.significantCommandInProgress : false
                indeterminate: mainWindow.currentTab ? mainWindow.currentTab.document.commandProgress < 0.0 ||
                    mainWindow.currentTab.document.commandProgress === 100.0 : false
            }

            Connections
            {
                target: mainWindow.currentTab && mainWindow.currentTab.document

                function onCommandSecondsRemainingChanged()
                {
                    // Only show the time remaining when it's above a threshold value
                    if(mainWindow.currentTab.document.commandSecondsRemaining > 10)
                        timerLabel.currentCommandVerb = mainWindow.currentTab.document.commandVerb;
                }

                function onCommandVerbChanged()
                {
                    // If we start a new command, reset the existing one
                    if(timerLabel.currentCommandVerb !== mainWindow.currentTab.document.commandVerb)
                        timerLabel.currentCommandVerb = "";
                }
            }

            Label
            {
                id: timerLabel

                property string currentCommandVerb

                visible: mainWindow.currentTab !== null &&
                    mainWindow.currentTab.document.significantCommandInProgress &&
                    mainWindow.currentTab.document.commandSecondsRemaining > 0 &&
                    currentCommandVerb.length > 0

                text:
                {
                    if(mainWindow.currentTab === null)
                        return "";

                    let minutes = Math.floor(mainWindow.currentTab.document.commandSecondsRemaining / 60);
                    let seconds = String(mainWindow.currentTab.document.commandSecondsRemaining % 60).padStart(2, "0");

                    return Utils.format(qsTr("{0}:{1}", "minutes and seconds remaining"), minutes, seconds);
                }
            }

            ToolBarButton
            {
                id: cancelButton

                implicitHeight: progressBar.implicitHeight
                implicitWidth: implicitHeight

                icon.name: "process-stop"
                text: qsTr("Cancel")

                visible: mainWindow.currentTab ? mainWindow.currentTab.document.significantCommandInProgress &&
                    mainWindow.currentTab.document.commandIsCancellable &&
                    !mainWindow.currentTab.document.commandIsCancelling : false

                onClicked:
                {
                    mainWindow.currentTab.document.cancelCommand();
                }
            }

            BusyIndicator
            {
                implicitWidth: cancelButton.implicitWidth
                implicitHeight: cancelButton.implicitHeight

                enabled: visible
                visible: mainWindow.currentTab ? mainWindow.currentTab.document.commandIsCancelling : false
            }

            DownloadProgress
            {
                id: downloadUI

                visible: application.downloadActive || waitingForOpen
                progress: application.downloadProgress

                onOpenClicked: (url) =>
                {
                    mainWindow.openUrl(url, true);
                    application.resumeDownload();
                }

                onCancelClicked: { application.cancelDownload(); }
            }
        }
    }

    Hubble
    {
        mainWindow: mainWindow // qmllint disable id-shadows-member
        title: qsTr("Resume/Pause Layout")
        alignment: Qt.AlignBottom | Qt.AlignLeft
        edges: Qt.LeftEdge | Qt.TopEdge
        target: pauseLayoutButton
        tooltipMode: true
        RowLayout
        {
            spacing: Constants.spacing
            Column
            {
                ToolBarButton { icon.name: "media-playback-start" }
                ToolBarButton { icon.name: "media-playback-stop" }
                ToolBarButton { icon.name: "media-playback-pause" }
            }
            Text
            {
                Layout.preferredWidth: 500
                wrapMode: Text.WordWrap
                textFormat: Text.StyledText
                text: qsTr("The graph layout system can be resumed or paused from here.<br>" +
                      "The layout system uses a <b>force-directed</b> model to position nodes. " +
                      "This improves the graph's visual navigability.<br><br>" +
                      "The process will automatically stop when it converges on a stable layout.");
            }
        }
    }

    function alertWhenCommandComplete()
    {
        alert(0);
    }

    onActiveChanged:
    {
        if(!currentTab)
            return;

        // Notify the user that a command is complete when the window isn't active
        if(active)
            currentTab.commandComplete.disconnect(alertWhenCommandComplete);
        else if(currentTab.document.significantCommandInProgress)
            currentTab.commandComplete.connect(alertWhenCommandComplete);
    }
}
