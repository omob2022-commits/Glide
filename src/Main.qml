import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    visible: Qt.platform.pluginName === "offscreen"
    flags: Qt.FramelessWindowHint | Qt.Window
    title: "Glide"
    width: backend.live ? (backend.panel ? 548 : 460) : 516
    height: backend.live ? (backend.panel ? liveBody.implicitHeight + 24 : chat.implicitHeight) : body.implicitHeight + 32
    color: "transparent"
    font.family: "Adwaita Sans"
    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground
    property int page: 0
    readonly property bool idle: backend.phase === "idle"
    readonly property bool recording: backend.phase === "recording"
    readonly property bool review: backend.phase === "share" || backend.phase === "review"
    readonly property color fg: theme.foreground
    readonly property color accent: theme.accent
    readonly property color muted: Qt.alpha(fg,0.76)
    readonly property color subtle: Qt.alpha(fg,0.075)
    readonly property color outline: Qt.alpha(fg,0.16)
    readonly property var modes: [qsTr("Guide"), qsTr("Assist"), qsTr("Auto")]
    readonly property var liveModes: [qsTr("Chat"), qsTr("Guide"), qsTr("Control")]
    readonly property var liveEngines: ["Terra Fast", "Sol Fast", "Astra Fast", "Astra"]
    property bool showRecent: false
    property bool inPanel: backend.live && backend.panel
    onInPanelChanged: {
        showRecent = false
        liveInput.resetDraft()
        if (inPanel) liveInput.forceActiveFocus()
    }
    function showInput() { page=0; prompt.forceActiveFocus() }
    function dismissPanel() {
        if (backend.live) backend.controls()
        else if (page === 3) page=2
        else if (page !== 0) showInput()
        else if (!idle) backend.stop()
        else win.hide()
    }
    function submit() {
        if (!idle || !prompt.text.trim()) return
        if (backend.live) backend.liveText(prompt.text)
        else backend.submit(prompt.text)
        prompt.clear()
    }
    onPageChanged: {
        if (page===2) {
            shortcutSearch.clear()
            backend.refreshShortcuts()
            shortcutSearch.forceActiveFocus()
        }
        if (page===3) {
            launcherSearch.clear()
            shortcutEditor.selected=""
            shortcutEditor.invalid=false
        }
    }
    onVisibleChanged: if (visible && !backend.live) showInput()
    Connections {
        target: backend
        function onDictated(text: string) { win.showInput(); prompt.text=text; prompt.selectAll() }
        function onChanged() {
            if (win.inPanel && backend.recent.length === 0 && liveInput.positionInHistory >= 0)
                liveInput.resetDraft()
            if (!backend.live && win.idle && win.page===0) prompt.forceActiveFocus()
        }
    }
    Shortcut { sequence: backend.stopKey.replace(/ /g,"").replace("Super","Meta"); onActivated: { backend.stop(); win.hide() } }
    Shortcut { sequence: backend.interfaceKey.replace(/ /g,"").replace("Super","Meta"); onActivated: backend.live ? backend.controls() : win.idle ? win.dismissPanel() : backend.interrupt() }
    Shortcut { sequence: backend.liveKey.replace(/ /g,"").replace("Super","Meta"); onActivated: backend.toggleLive() }
    Shortcut { sequence: "Ctrl+Shift+A"; enabled: win.idle && !backend.live; onActivated: { win.page=3; backend.refreshShortcuts(); shortcutName.forceActiveFocus() } }
    Shortcut { sequence: "Ctrl+H"; enabled: win.inPanel; onActivated: win.showRecent = !win.showRecent }
    Shortcut { sequence: "Ctrl+Q"; onActivated: Qt.quit() }
    Shortcut { sequence: "Ctrl+W"; onActivated: { backend.stop(); win.hide() } }
    Shortcut { sequence: "Escape"; onActivated: win.dismissPanel() }
    Shortcut { sequence: "Ctrl+M"; onActivated: backend.live ? backend.mute() : backend.mic() }
    Shortcut { sequence: "Ctrl+Return"; enabled: win.review; onActivated: backend.approve() }
    Shortcut { sequence: "Ctrl+,"; enabled: win.idle && !backend.live; onActivated: win.page===1 ? win.showInput() : win.page=1 }
    Shortcut { sequence: "F1"; enabled: win.idle && !backend.live; onActivated: win.page===2 ? win.showInput() : win.page=2 }
    Shortcut { sequence: "Ctrl+?"; enabled: win.idle && !backend.live; onActivated: win.page===2 ? win.showInput() : win.page=2 }
    component Copy: Text {
        color: win.fg
        font.family: win.font.family
        font.pixelSize: 14
        textFormat: Text.PlainText
        verticalAlignment: Text.AlignVCenter
    }
    component Tool: AbstractButton {
        id: tool
        property bool solid: false
        property bool symbol: true
        property string hint: text
        property int side: 32
        implicitWidth: symbol ? side : Math.max(side,caption.implicitWidth+24)
        implicitHeight: side
        hoverEnabled: true
        Accessible.name: hint || text
        background: Rectangle {
            radius: height/2
            color: tool.solid ? win.accent : tool.hovered || tool.visualFocus ? win.outline : tool.symbol ? "transparent" : win.subtle
            opacity: tool.down ? 0.65 : 1
            border.color: tool.visualFocus ? win.fg : "transparent"
        }
        contentItem: Copy {
            id: caption
            color: tool.solid ? theme.accentForeground : win.fg
            font.family: tool.symbol ? "JetBrainsMono Nerd Font" : win.font.family
            font.pixelSize: tool.symbol ? 17 : 13
            font.weight: tool.symbol ? Font.Normal : Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            text: tool.text
        }
        ToolTip.visible: visible && hovered && hint.length>0
        ToolTip.delay: 350
        ToolTip.text: hint
    }
    component ShortcutSearch: TextField {
        id: searchBox
        Layout.fillWidth: true
        implicitHeight: 36
        maximumLength: 100
        leftPadding: 12
        topPadding: 0
        bottomPadding: 0
        Accessible.name: qsTr("Search by shortcut name or keys")
        color: win.fg
        font.pixelSize: 14
        background: Rectangle { color: win.subtle; radius: 10; border.color: parent.activeFocus ? win.accent : win.outline }
        Copy {
            anchors.verticalCenter: parent.verticalCenter
            x: 12
            visible: !searchBox.text && !searchBox.preeditText
            text: searchBox.Accessible.name
            color: win.muted
        }
        function matches(line) {
            const clean = s => s.toLowerCase().replace(/[\s+·]/g,"")
            return clean(line).includes(clean(text))
        }
    }
    component Choice: RowLayout {
        id: group
        required property string label
        required property string option
        required property var options
        property var values: [0,1,2]
        Layout.fillWidth: true
        Copy { Layout.fillWidth: true; text: group.label; wrapMode: Text.Wrap }
        Rectangle {
            implicitHeight: 36
            implicitWidth: backend.live ? 322 : 290
            radius: 11
            color: win.subtle
            RowLayout {
                spacing: 2
                anchors.fill: parent
                anchors.margins: 3
                Repeater {
                    model: group.options
                    delegate: AbstractButton {
                        id: optionButton
                        required property int index
                        required property string modelData
                        readonly property bool chosen: backend.prefs[group.option] == group.values[index]
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.fillHeight: true
                        text: modelData
                        hoverEnabled: true
                        ToolTip.visible: hovered
                        ToolTip.delay: 400
                        ToolTip.text: group.option==="liveMode" ? [
                            qsTr("Only text goes to Codex. The microphone runs locally."),
                            qsTr("Glide sees the selected view and shows guidance."),
                            qsTr("Glide sees the selected view. Glide can click, type and use shortcuts without asking.")
                        ][index] : group.option==="liveEngine" ? (group.values[index]===2 ? qsTr("Standard speed with Astra 6.3") :
                            qsTr("Priority processing can use more of your allowance.")) :
                            group.option==="speechPause" ? [
                                qsTr("Respond sooner after a short pause."),
                                qsTr("Allow a natural pause between words."),
                                qsTr("Wait longer if I pause mid-sentence.")
                            ][index] : group.option==="hideAfter" ? [
                                qsTr("Hide action confirmations after 4 seconds. Give longer replies more time."),
                                qsTr("Hide finished replies after 8 seconds."),
                                qsTr("Leave replies visible until I clear them or speak again.")
                            ][index] : group.option==="scope" ? (index===0 ? qsTr("Follow the focused app across windows") :
                            qsTr("Share everything visible on the focused display")) :
                            group.label + "  ·  " + modelData
                        contentItem: Copy {
                            horizontalAlignment: Text.AlignHCenter
                            font.pixelSize: 13
                            font.weight: optionButton.chosen ? Font.Bold : Font.Medium
                            fontSizeMode: Text.HorizontalFit
                            minimumPixelSize: 10
                            color: optionButton.chosen ? theme.accentForeground : win.fg
                            text: optionButton.text
                        }
                        background: Rectangle {
                            radius: 8
                            color: optionButton.chosen ? win.accent : optionButton.hovered || optionButton.visualFocus ? win.outline : "transparent"
                        }
                        onClicked: backend.setOption(group.option, group.values[index])
                    }
                }
            }
        }
    }
    component PauseChoice: Choice {
        label: qsTr("Speech pause"); option: "speechPause"
        options: [qsTr("Quick"),qsTr("Normal"),qsTr("Patient")]
    }
    component HideChoice: Choice {
        label: qsTr("Hide replies"); option: "hideAfter"
        options: [qsTr("Auto"),"8 s",qsTr("Manual")]
    }
    component Line: Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: win.outline }
    component Tip: Copy { Layout.fillWidth: true; wrapMode: Text.Wrap; color: win.muted; font.pixelSize: 13 }
    Rectangle {
        anchors.fill: parent
        visible: !backend.transparent && !backend.live
        radius: 22
        color: theme.background
        border.color: Qt.alpha(win.accent,0.56)
        border.width: 1
        ColumnLayout {
            id: body
            spacing: 10
            x: 18
            y: 16
            width: parent.width-36
            LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
            LayoutMirroring.childrenInherit: true
            RowLayout {
                Layout.fillWidth: true
                spacing: 7
                Row {
                    Layout.preferredWidth: 26
                    Layout.preferredHeight: 24
                    spacing: 2
                    Repeater {
                        model: [8,16,23,13,7]
                        delegate: Rectangle {
                            id: bar
                            required property int modelData
                            required property int index
                            radius: 2
                            width: 3.5
                            height: modelData
                            y: (24-height)/2
                            color: win.accent
                            SequentialAnimation on scale {
                                running: !win.idle && !win.review
                                loops: Animation.Infinite
                                NumberAnimation { to: 0.45; duration: 160 + bar.index*40 }
                                NumberAnimation { to: 1; duration: 300 }
                                onStopped: bar.scale=1
                            }
                        }
                    }
                }
                Copy {
                    text: win.page===1 ? qsTr("Glide settings") : win.page===2 ? qsTr("Shortcuts") : win.page===3 ? qsTr("Add shortcut") : "Glide"
                    font.pixelSize: 16; font.weight: Font.Bold
                }
                Copy { visible: win.page===0; color: win.muted; font.pixelSize: 12; text: "Astra 6.3  ·  "+qsTr("Low") }
                Item { Layout.fillWidth: true }
                Copy { color: win.accent; font.pixelSize: 12; text: backend.meter }
                Tool {
                    visible: win.page===0 && win.idle
                    text: ""; hint: qsTr("Settings") + "  Ctrl+,"
                    objectName: "settings"
                    onClicked: { win.page=1; backend.refresh() }
                }
                Tool { visible: win.page<=1 && win.idle; text: ""; hint: qsTr("Shortcuts")+"  F1"; onClicked: win.page=2 }
                Tool {
                    text: win.page!==0 ? "" : ""
                    hint: win.page!==0 ? qsTr("Done") : win.idle ? qsTr("Hide") : qsTr("Stop")
                    onClicked: win.dismissPanel()
                }
            }
            ScrollView {
                id: settingsScroll
                visible: win.page===1
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(settingsBody.implicitHeight, Math.max(290,Screen.height-172))
                contentWidth: availableWidth
                contentHeight: settingsBody.implicitHeight
                clip: true
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ColumnLayout {
                    id: settingsBody
                    width: settingsScroll.availableWidth - (settingsScroll.contentHeight>settingsScroll.height ? 10 : 0)
                    spacing: 6
                    Line {}
                    Choice { label: qsTr("Live session"); option: "liveMode"; options: win.liveModes }
                    Choice { label: qsTr("Live model"); option: "liveEngine"; options: win.liveEngines; values: [0,3,1,2] }
                    Choice { label: qsTr("Share"); option: "scope"; options: [qsTr("Active window"),qsTr("Display")] }
                    Choice { label: qsTr("Reply text"); option: "textSize"; options: [qsTr("Small"),qsTr("Medium"),qsTr("Large")] }
                    PauseChoice {}
                    HideChoice {}
                    Choice { label: qsTr("Show my words"); option: "captions"; options: [qsTr("Off"),qsTr("On")]; values: [false,true] }
                    Line {}
                    Choice { label: qsTr("Command bar"); option: "mode"; options: win.modes }
                    Tip { text: [qsTr("Explain or point. Never click or type."), qsTr("Review clicks, typing and sensitive keys. Navigation can run automatically."), qsTr("Clicks run automatically and can submit forms. Typing and sensitive keys still require review.")][Number(backend.prefs.mode)] }
                    Choice { label: qsTr("Usage target"); option: "target"; options: ["90 min","105 min","120 min"]; values: [90,105,120] }
                    Choice { label: qsTr("Keep in reserve"); option: "reserve"; options: ["5%","10%","20%"]; values: [5,10,20] }
                    Choice { label: qsTr("Image width"); option: "size"; options: ["800 px","1024 px","1280 px"]; values: [800,1024,1280] }
                    Choice { label: qsTr("Pointer speed"); option: "speed"; options: [qsTr("Slow"),qsTr("Normal"),qsTr("Fast")] }
                    Choice { label: qsTr("Bar position"); option: "top"; options: [qsTr("Bottom"),qsTr("Top")]; values: [false,true] }
                    Choice { label: qsTr("Voice commands"); option: "autoVoice"; options: [qsTr("Review text"),qsTr("Run directly")]; values: [false,true] }
                    Line {}
                    Copy { text: qsTr("Custom instructions"); font.weight: Font.DemiBold }
                    Rectangle {
                        Layout.fillWidth: true; implicitHeight: 68
                        radius: 11; color: win.subtle
                        border.color: custom.activeFocus ? win.accent : "transparent"
                        ScrollView {
                            anchors.fill: parent
                            anchors.margins: 5
                            clip: true
                            TextArea {
                                id: custom
                                text: backend.prefs.custom || ""
                                Copy {
                                    anchors.fill: parent
                                    anchors.margins: 7
                                    wrapMode: Text.Wrap
                                    visible: !custom.text && !custom.preeditText
                                    text: qsTr("For example, always ask before opening a new tab.")
                                    color: win.muted
                                }
                                wrapMode: TextEdit.Wrap
                                font.pixelSize: 14
                                background: null
                                color: win.fg
                                onTextChanged: {
                                    if(text.length>600) remove(600,text.length)
                                    if(win.page===1 && text!==backend.prefs.custom)backend.setOption("custom",text)
                                }
                            }
                        }
                    }
                    Tip { text: backend.stats; font.pixelSize: 12 }
                    Tip { text: qsTr("Target per five hours is an estimate. Parakeet runs locally. Approved window views and requests go to Codex.") }
                }
            }
            ColumnLayout {
                visible: win.page===2
                spacing: 9
                Layout.fillWidth: true
                Line {}
                Repeater {
                    model: [[qsTr("Show or interrupt"),backend.interfaceKey],[qsTr("Start or end live session"),backend.liveKey],[qsTr("Stop and hide"),backend.stopKey],[qsTr("Approve"),"Ctrl + Enter"],[qsTr("Settings"),"Ctrl + ,"],[qsTr("Shortcuts"),"F1"],[qsTr("Quit"),"Ctrl + Q"]]
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        Copy { text: parent.modelData[0]; Layout.fillWidth: true }
                        Copy { text: parent.modelData[1]; color: win.accent; font.weight: Font.DemiBold }
                    }
                }
                Line {}
                RowLayout {
                    Layout.fillWidth: true
                    Copy { text: qsTr("Omarchy shortcuts")+"  ·  "+backend.shortcuts.length; font.weight: Font.Bold; Layout.fillWidth: true }
                    Tool {
                        objectName: "newShortcut"
                        text: qsTr("Add shortcut"); symbol: false; solid: true
                        hint: qsTr("Give a desktop shortcut a name you can say")
                        onClicked: { win.page=3; backend.refreshShortcuts(); shortcutName.forceActiveFocus() }
                    }
                }
                Tip { text: qsTr("Say “open” and a name, or “run shortcut” and its label.") }
                ShortcutSearch { id: shortcutSearch; objectName: "shortcutSearch" }
                ListView {
                    id: bindingsList
                    objectName: "bindingsList"
                    Tip { visible: bindingsList.count===0; text: shortcutSearch.text ? qsTr("No matching shortcuts") : qsTr("Shortcuts appear when connected to Hyprland.") }
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(238,Math.max(80,Screen.height-494)); clip: true
                    model: win.page!==2 ? [] : backend.personal.map(s => s+"\talias").concat(backend.shortcuts.filter(s =>
                        !backend.personal.some(p => p.split("\t")[0]===s.split("\t")[0] && p.split("\t")[1]!==qsTr("Unavailable"))
                    ),backend.manualKeys.map(s=>s+"\tmanual")).filter(s=>shortcutSearch.matches(s))
                    ScrollBar.vertical: ScrollBar {}
                    delegate: RowLayout {
                        id: shortcutRow
                        required property string modelData
                        required property int index
                        width: ListView.view.width - 14; height: 32
                        readonly property var fields: modelData.split("\t")
                        Copy { text: shortcutRow.fields[0]; Layout.fillWidth: true; elide: Text.ElideRight }
                        Copy { visible: shortcutRow.fields[2]==="manual"; text: qsTr("Manual"); font.pixelSize: 12; color: win.muted }
                        Copy { text: shortcutRow.fields[1].replace(/\+([a-z])$/, function(_m,k) {return "+"+k.toUpperCase()}); color: win.muted; elide: Text.ElideMiddle; Layout.maximumWidth: 232 }
                        Tool {
                            visible: shortcutRow.fields[2]==="alias"
                            text: ""; side: 28
                            hint: qsTr("Remove this spoken name from Glide")
                            onClicked: backend.removeShortcut(shortcutRow.modelData.split("\t")[0])
                        }
                    }
                }
            }
            ColumnLayout {
                id: shortcutEditor
                visible: win.page===3
                property string selected: ""
                property bool invalid: false
                spacing: 10
                Layout.fillWidth: true
                Line {}
                Tip { text: qsTr("Choose a shortcut to give it another spoken name. Check what it does first.") }
                ShortcutSearch { id: launcherSearch; objectName: "launcherSearch" }
                ListView {
                    id: launchers
                    Layout.preferredHeight: Math.min(222,Math.max(110,Screen.height-346))
                    Layout.fillWidth: true
                    clip: true
                    model: win.page!==3 ? [] : backend.launchers.filter(s=>launcherSearch.matches(s))
                    ScrollBar.vertical: ScrollBar {}
                    Copy {
                        visible: launchers.count===0
                        width: parent.width; wrapMode: Text.Wrap
                        text: launcherSearch.text ? qsTr("No matching shortcuts") : qsTr("Shortcuts appear when connected to Hyprland.")
                    }
                    delegate: AbstractButton {
                        id: launcher
                        required property string modelData
                        width: ListView.view.width - 14; height: 34
                        hoverEnabled: true
                        Accessible.name: modelData
                        background: Rectangle {
                            radius: 10
                            color: shortcutEditor.selected===launcher.modelData ? win.accent : launcher.hovered ? win.outline : win.subtle
                        }
                        contentItem: Copy {
                            leftPadding: 12; rightPadding: 12
                            color: shortcutEditor.selected===launcher.modelData ? theme.accentForeground : win.fg
                            elide: Text.ElideMiddle
                            text: launcher.modelData
                        }
                        ToolTip.visible: visible && hovered && win.page===3
                        ToolTip.delay: 400
                        ToolTip.text: modelData
                        onClicked: { shortcutEditor.selected=modelData; shortcutEditor.invalid=false; shortcutName.forceActiveFocus() }
                    }
                }
                Copy {
                    Layout.fillWidth: true
                    elide: Text.ElideMiddle
                    text: shortcutEditor.selected || qsTr("Select a shortcut above")
                    color: win.accent
                }
                RowLayout {
                    Layout.fillWidth: true
                    TextField {
                        id: shortcutName
                        objectName: "shortcutName"
                        Layout.fillWidth: true
                        implicitHeight: 42
                        leftPadding: 12
                        maximumLength: 40
                        font.pixelSize: 15; color: win.fg
                        background: Rectangle { radius: 12; color: win.subtle; border.color: shortcutName.activeFocus ? win.accent : win.outline }
                        Copy { anchors.verticalCenter: parent.verticalCenter; x:12; visible: !shortcutName.text && !shortcutName.preeditText; color:win.muted; text: qsTr("Spoken name, for example notes") }
                        onTextEdited: shortcutEditor.invalid=false
                        onAccepted: if (saveName.enabled) saveName.click()
                    }
                    Tool { text: qsTr("Back"); symbol: false; hint: qsTr("Return to shortcuts"); onClicked: win.page=2 }
                    Tool {
                        id: saveName
                        text: qsTr("Add"); symbol: false; solid: true
                        enabled: shortcutEditor.selected.length>0 && shortcutName.text.trim().length>0
                        opacity: enabled ? 1 : 0.45
                        hint: qsTr("Save this name for the selected shortcut")
                        onClicked: {
                            if (backend.addShortcut(shortcutName.text,shortcutEditor.selected)) {
                                shortcutName.clear()
                                shortcutEditor.selected=""
                                shortcutEditor.invalid=false
                                win.page=2
                                bindingsList.positionViewAtBeginning()
                            } else shortcutEditor.invalid=true
                        }
                    }
                }
                Tip { visible: shortcutEditor.invalid; text: qsTr("Choose an available shortcut and a unique name starting with a letter or number.") }
            }
            ColumnLayout {
                visible: win.page===0 && backend.status.length>0
                Layout.fillWidth: true
                spacing: 8
                Image {
                    visible: backend.preview.length>0
                    Layout.preferredHeight: visible ? 205 : 0
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    source: backend.preview
                    cache: false
                    fillMode: Image.PreserveAspectFit
                }
                ScrollView {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(218,report.implicitHeight)
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    Column {
                        id: report
                        spacing: 4
                        width: body.width-12
                        Copy {
                            text: backend.status; font.pixelSize: 15; font.weight: Font.Medium
                            width: parent.width; wrapMode: Text.Wrap
                        }
                        Copy {
                            visible: text.length>0
                            text: backend.detail; color: win.muted; font.pixelSize: 13
                            width: parent.width; wrapMode: Text.Wrap
                        }
                    }
                }
                RowLayout {
                    visible: !win.idle; Layout.fillWidth: true
                    Copy { text: backend.stopKey; font.pixelSize: 12; color: win.muted; Layout.fillWidth: true }
                    Tool { visible: !win.recording && backend.phase!=="speech"; hint: qsTr("Stop and return to your request"); text: qsTr("Edit"); symbol: false; onClicked: backend.interrupt() }
                    Tool { hint: qsTr("Cancel the current task"); text: qsTr("Stop"); symbol: false; onClicked: backend.stop() }
                    Tool {
                        visible: win.review || win.recording
                        solid: true; symbol: false
                        text: win.recording ? qsTr("Finish voice") : backend.phase==="share" ? (backend.desktop ? qsTr("Share once") : qsTr("Share for task")) : qsTr("Approve")
                        onClicked: win.recording ? backend.mic() : backend.approve()
                    }
                }
            }
            Rectangle {
                visible: win.page===0 && win.idle
                Layout.fillWidth: true; implicitHeight: 54
                radius: 17; color: win.subtle
                border.color: prompt.activeFocus ? Qt.alpha(win.accent,0.52) : win.outline
                RowLayout {
                    anchors.fill: parent; anchors.margins: 7; spacing: 4
                    TextField {
                        id: prompt
                        objectName: "prompt"
                        focus: true
                        Layout.fillWidth: true
                        background: null
                        color: win.fg
                        Copy {
                            anchors.verticalCenter: parent.verticalCenter
                            x: 9
                            visible: !prompt.text && !prompt.preeditText
                            text: qsTr("What should I do?")
                            font.pixelSize: 16; color: win.muted
                        }
                        font.pixelSize: 16
                        selectionColor: win.accent; selectedTextColor: theme.accentForeground
                        maximumLength: 2000
                        leftPadding: 9; topPadding: 0; bottomPadding: 0
                        onAccepted: win.submit()
                    }
                    Tool {
                        text: qsTr("Live"); hint: qsTr("Start or end live session")+"  "+backend.liveKey
                        symbol: false; solid: !prompt.text.trim(); side: 38
                        onClicked: backend.toggleLive()
                    }
                    Tool {
                        text: ""; hint: qsTr("Toggle microphone")+"  Ctrl+M"
                        side: 38
                        onClicked: backend.mic()
                    }
                    Tool {
                        text: ""; hint: qsTr("Run")
                        visible: prompt.text.trim().length>0
                        solid: true; side: 40; onClicked: win.submit()
                    }
                }
            }
        }
    }
    // Only the clear pill accepts mouse events. The layer stays transparent
    // to input everywhere else, including both speech bubbles.
    readonly property rect clearRect: Qt.rect(332, 0, 128, 36)
    readonly property bool hasChat: !backend.cleared && (backend.reply.length>0 ||
        (backend.prefs.captions && backend.transcript.length>0))
    readonly property color plum: theme.light ? "#f6efff" : "#251937"
    readonly property color violet: theme.light ? "#682ab0" : "#dfbaff"
    Column {
        id: chat
        visible: backend.live && !backend.panel
        opacity: backend.transparent ? 0 : 1
        width: 460
        spacing: 8
        Item {
            width: parent.width; height: 36
            Rectangle {
                anchors.right: parent.right
                anchors.rightMargin: win.hasChat ? 136 : 0
                height: parent.height
                width: Math.min((clearHint.visible ? clearHint.implicitWidth : stateRow.implicitWidth)+26,324)
                radius: 18
                color: theme.background
                border.color: Qt.alpha(win.violet,0.38)
                Copy {
                    id: clearHint
                    visible: clearPill.visible && clearPill.hovered
                    anchors.centerIn: parent
                    text: qsTr("Say “clear text on screen”")
                    color: win.violet; font.pixelSize: 13; font.weight: Font.DemiBold
                }
                Row {
                    id: stateRow
                    visible: !clearHint.visible
                    anchors.centerIn: parent
                    spacing: 9
                    Row {
                        height: 20
                        spacing: 2
                        Repeater {
                            model: [7,12,18,11,6]
                            delegate: Rectangle {
                                required property int modelData
                                width: 3; radius: 1.5
                                height: backend.muted ? 3 : 3 + modelData*(0.36 + backend.level*0.55)
                                y: (20-height)/2
                                color: backend.muted ? win.muted : win.violet
                                Behavior on height { NumberAnimation { duration: 65 } }
                            }
                        }
                    }
                    Copy {
                        height: 20
                        font.pixelSize: 13; font.weight: Font.DemiBold
                        text: backend.phase==="hearing" ? qsTr("Listening…") :
                              backend.phase==="acting" ? qsTr("Working") : backend.watching ? qsTr("Following") :
                              !win.idle ? qsTr("Responding") : backend.muted ? qsTr("Muted") : qsTr("Listening")
                    }
                    Rectangle { height: 12; y: 4; width: 1; color: win.outline }
                    Copy {
                        height: 20; color: win.muted; font.pixelSize: 12
                        text: backend.paused || backend.prefs.liveMode===0 ? qsTr("Screen off") :
                              win.liveModes[backend.prefs.liveMode]+"  ·  "+(backend.prefs.scope===1 ? qsTr("Display") : qsTr("Active window"))
                    }
                }
            }
            Tool {
                id: clearPill
                objectName: "clearText"
                visible: win.hasChat
                enabled: !backend.transparent
                x: win.clearRect.x; y: win.clearRect.y
                width: win.clearRect.width; height: win.clearRect.height
                symbol: false
                text: qsTr("Clear text")
                hint: ""
                Accessible.description: qsTr("Say “clear text on screen” to hide both bubbles and keep the conversation.")
                background: Rectangle {
                    radius: 18
                    color: clearPill.hovered ? win.violet : win.plum
                    border.color: Qt.alpha(win.violet,0.55)
                }
                contentItem: Row {
                    spacing: 6
                    leftPadding: Math.max(2, (clearPill.width-clearCaption.implicitWidth-20)/2)
                    Copy { text: "×"; font.pixelSize: 20; height: 36; color: clearPill.hovered ? win.plum : win.violet }
                    Copy {
                        id: clearCaption
                        height: 36; text: clearPill.text; font.pixelSize: 13; font.weight: Font.DemiBold
                        color: clearPill.hovered ? win.plum : win.violet
                    }
                }
                onClicked: if (!backend.transparent) backend.clearText()
            }
        }
        Rectangle {
            visible: win.hasChat && backend.prefs.captions && backend.transcript.length>0
            height: said.implicitHeight+17
            width: Math.min(398,said.implicitWidth+28)
            x: parent.width-width
            radius: 16; topRightRadius: 4
            color: theme.background
            border.color: win.outline
            Copy {
                id: said
                anchors.centerIn: parent
                width: parent.width-28
                text: backend.transcript
                font.pixelSize: 14
                color: win.fg
                elide: Text.ElideLeft
            }
        }
        Rectangle {
            visible: win.hasChat && backend.reply.length>0
            width: Math.min(440,answer.implicitWidth+32)
            height: Math.min(126,answer.implicitHeight)+22+(moreText.visible ? 22 : 0)
            radius: 18; topLeftRadius: 4
            color: win.plum
            border.color: Qt.alpha(win.violet,0.42)
            Item {
                anchors.fill: parent
                anchors.margins: 11
                anchors.bottomMargin: moreText.visible ? 33 : 11
                clip: true
                Copy {
                    id: answer
                    objectName: "liveReply"
                    text: backend.reply
                    width: parent.width - 10
                    x: 5
                    y: Math.min(0,parent.height-implicitHeight)
                    font.pixelSize: [15,17,20][backend.prefs.textSize]
                    font.weight: Font.Medium
                    color: win.violet
                    wrapMode: Text.Wrap
                    lineHeight: 1.08
                }
            }
            Copy {
                id: moreText
                visible: answer.implicitHeight > 126 && (win.idle || backend.watching) && backend.recent.length > 0
                anchors.left: parent.left; anchors.leftMargin: 16
                anchors.bottom: parent.bottom; anchors.bottomMargin: 9
                text: backend.interfaceKey + "  →  " + qsTr("Recent")
                color: win.violet
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
        }
    }
    Rectangle {
        anchors.fill: parent
        visible: backend.live && backend.panel
        color: theme.background
        radius: 20
        border.color: Qt.alpha(win.accent, 0.60)
        ColumnLayout {
            id: liveBody
            width: parent.width - 32
            x: 16
            y: 12
            spacing: 8
            LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
            LayoutMirroring.childrenInherit: true
            RowLayout {
                Layout.fillWidth: true
                Copy { text: qsTr("Live session"); font.pixelSize: 16; font.weight: Font.Bold }
                Copy { text: qsTr("Capture paused"); font.pixelSize: 12; color: win.accent; Layout.fillWidth: true }
                Copy { text: backend.liveMeter; color: win.muted; font.pixelSize: 12; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 10; Layout.maximumWidth: 244 }
            }
            ColumnLayout {
                visible: backend.panel
                spacing: 8
                Layout.fillWidth: true
                Line {}
                ScrollView {
                    id: liveSettings
                    visible: !win.showRecent
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(controls.implicitHeight, Math.max(180, Screen.height-218))
                    contentWidth: availableWidth
                    contentHeight: controls.implicitHeight
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ColumnLayout {
                        id: controls
                        width: liveSettings.availableWidth - (liveSettings.contentHeight>liveSettings.height ? 10 : 0)
                        spacing: 4
                        Choice { label: qsTr("Live session"); option: "liveMode"; options: win.liveModes }
                        Choice { label: qsTr("Live model"); option: "liveEngine"; options: win.liveEngines; values: [0,3,1,2] }
                        Choice { label: qsTr("Share"); option: "scope"; options: [qsTr("Active window"),qsTr("Display")] }
                        Choice { label: qsTr("Reply text"); option: "textSize"; options: [qsTr("Small"),qsTr("Medium"),qsTr("Large")] }
                        Choice { label: qsTr("Show my words"); option: "captions"; options: [qsTr("Off"),qsTr("On")]; values: [false,true] }
                        PauseChoice {}
                        HideChoice {}
                        Choice { label: qsTr("Bar position"); option: "top"; options: [qsTr("Bottom"),qsTr("Top")]; values: [false,true] }
                        Tip {
                            text: backend.prefs.liveMode===0 || backend.paused ? qsTr("Only text goes to Codex. The microphone runs locally.") :
                                  backend.prefs.liveMode===1 ? qsTr("Glide sees the selected view and shows guidance.") :
                                  qsTr("Glide sees the selected view. Glide can click, type and use shortcuts without asking.")
                        }
                    }
                }
                ColumnLayout {
                    visible: win.showRecent
                    Layout.fillWidth: true
                    Layout.preferredHeight: liveSettings.Layout.preferredHeight
                    RowLayout {
                        Layout.fillWidth: true
                        Copy {
                            text: qsTr("Recent") + "  ·  " + qsTr("This session only")
                            font.weight: Font.DemiBold
                            Layout.fillWidth: true
                            color: win.violet
                        }
                        Tool {
                            text: qsTr("Forget"); symbol: false
                            hint: qsTr("Clear recent requests, replies and conversation memory")
                            onClicked: { liveInput.resetDraft(); backend.forgetSessionText() }
                        }
                    }
                    ListView {
                        id: recentList
                        objectName: "recentList"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 8
                        model: backend.recent
                        ScrollBar.vertical: ScrollBar {}
                        Copy {
                            anchors.centerIn: parent
                            visible: recentList.count===0
                            color: win.muted
                            text: qsTr("No recent replies.")
                        }
                        delegate: Rectangle {
                            id: entry
                            required property int index
                            required property var modelData
                            width: recentList.width - 12
                            height: exchange.implicitHeight + 20
                            radius: 14
                            color: win.subtle
                            ColumnLayout {
                                id: exchange
                                x: 12; y: 10
                                width: parent.width - 24
                                spacing: 6
                                RowLayout {
                                    Copy {
                                        Layout.fillWidth: true
                                        text: entry.modelData.prompt
                                        elide: Text.ElideRight
                                        font.weight: Font.DemiBold
                                    }
                                    Tool {
                                        text: qsTr("Edit"); symbol: false; side: 28
                                        hint: qsTr("Edit this request before sending it again")
                                        onClicked: {
                                            liveInput.positionInHistory = entry.index
                                            liveInput.edit(entry.modelData.prompt)
                                        }
                                    }
                                    Tool {
                                        text: copied.running ? qsTr("Copied") : qsTr("Copy")
                                        symbol: false; side: 28
                                        hint: qsTr("Copy the full reply")
                                        onClicked: {
                                            fullText.selectAll()
                                            fullText.copy()
                                            fullText.deselect()
                                            copied.restart()
                                        }
                                        Timer { id: copied; interval: 1400 }
                                    }
                                }
                                TextEdit {
                                    id: fullText
                                    Layout.fillWidth: true
                                    text: entry.modelData.answer
                                    textFormat: TextEdit.PlainText
                                    color: win.violet
                                    readOnly: true
                                    selectByMouse: true
                                    wrapMode: TextEdit.Wrap
                                    font.pixelSize: 15
                                }
                            }
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    TextField {
                        id: liveInput
                        objectName: "liveInput"
                        Layout.fillWidth: true
                        implicitHeight: 42
                        leftPadding: 12
                        font.pixelSize: 15
                        color: win.fg
                        maximumLength: 2000
                        property int positionInHistory: -1
                        property string draft: ""
                        function resetDraft() { clear(); draft = ""; positionInHistory = -1 }
                        function edit(words) {
                            text = words
                            forceActiveFocus()
                            cursorPosition = text.length
                        }
                        function browse(delta) {
                            const next = positionInHistory + delta
                            if (next < -1 || next >= backend.recent.length) return
                            if (positionInHistory === -1) draft = text
                            positionInHistory = next
                            edit(next === -1 ? draft : backend.recent[next].prompt)
                        }
                        Keys.onUpPressed: browse(1)
                        Keys.onDownPressed: browse(-1)
                        background: Rectangle { color: win.subtle; radius: 12; border.color: liveInput.activeFocus ? win.accent : win.outline }
                        Copy {
                            anchors.verticalCenter: parent.verticalCenter; x: 12
                            visible: !liveInput.text && !liveInput.preeditText
                            text: qsTr("Type a follow-up and press Enter") + (backend.recent.length ? "   ·   ↑ " + qsTr("Edit") : "")
                            color: win.muted
                        }
                        onAccepted: if (text.trim()) backend.liveText(text)
                    }
                    Tool {
                        text: win.showRecent ? qsTr("Settings") : qsTr("Recent")
                        symbol: false; side: 38
                        hint: text + "   Ctrl + H"
                        onClicked: { win.showRecent = !win.showRecent; liveInput.forceActiveFocus() }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Tool { hint: qsTr("Toggle the microphone for the resumed session"); text: backend.muted ? qsTr("Unmute") : qsTr("Mute"); symbol: false; onClicked: backend.mute() }
                    Tool { hint: qsTr("Toggle screen sharing and desktop control"); visible: backend.prefs.liveMode!==0; text: backend.paused ? qsTr("Resume sharing") : qsTr("Pause sharing"); symbol: false; onClicked: backend.pauseSharing() }
                    Item { Layout.fillWidth: true }
                    Tool { hint: qsTr("Stop capture and forget this conversation"); text: qsTr("End"); symbol: false; onClicked: backend.endLive() }
                    Tool { hint: qsTr("Return to the desktop and continue listening"); text: qsTr("Resume"); symbol: false; solid: true; onClicked: backend.controls() }
                }
            }
        }
    }
}
