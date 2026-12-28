import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 760
    height: 680
    minimumWidth: 560
    minimumHeight: 520
    visible: true
    title: qsTr("Topbar Installer")
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property string shellState: backend.shellStatus

    readonly property var pluginList: [
        {
            id: "naongagondwe.android-mount",
            name: qsTr("Android Mount"),
            description: qsTr("Mount and unmount Android phones over MTP from the bar.")
        },
        {
            id: "naongagondwe.file-transfers",
            name: qsTr("File Transfers"),
            description: qsTr("Shows Folio copy and move progress in the bar, with cancel.")
        },
        {
            id: "naongagondwe.audio",
            name: qsTr("My Audio"),
            description: qsTr("Audio panel clone with a Restart audio button beside mute.")
        },
        {
            id: "naongagondwe.agents",
            name: qsTr("My Agents"),
            description: qsTr("AI agent usage panel clone.")
        },
        {
            id: "tahayvr.theme-marketplace",
            name: qsTr("Theme Marketplace"),
            description: qsTr("Browse and install themes from the bar.")
        },
        {
            id: "wian47.removable-drives",
            name: qsTr("Removable Drives"),
            description: qsTr("Installed but left off the bar, matching the backup.")
        }
    ]

    function statusFor(state) {
        if (!state)
            return qsTr("Not installed")
        if (state.installed && state.wanted && state.onBar)
            return qsTr("Installed · on the bar")
        if (state.installed && state.wanted)
            return qsTr("Installed · not on the bar")
        if (state.installed)
            return qsTr("Installed · off the bar")
        return qsTr("Not installed")
    }

    Shortcut { sequence: "?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; onActivated: if (!backend.busy) backend.install() }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 28
            spacing: 16

            Label {
                text: qsTr("Topbar Installer")
                font.pixelSize: 26
                font.bold: true
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Restores the backed-up topbar plugins into your Omarchy config and puts them back on the bar in your usual order.")
                wrapMode: Text.Wrap
                opacity: 0.8
            }

            // Missing packages, only when something is not installed.
            Rectangle {
                Layout.fillWidth: true
                visible: backend.missingPackages.length > 0
                implicitHeight: missingRow.implicitHeight + 24
                color: theme.colors.selection
                radius: theme.radius

                RowLayout {
                    id: missingRow
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 12

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Missing packages: %1").arg(backend.missingPackages.join(", "))
                        wrapMode: Text.Wrap
                        color: theme.foreground
                    }

                    Button {
                        text: qsTr("Install packages")
                        enabled: !backend.busy
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        onClicked: backend.installPackages()
                    }
                }
            }

            Label {
                visible: win.shellState === "offline" || win.shellState === "missing"
                Layout.fillWidth: true
                text: win.shellState === "offline"
                      ? qsTr("The Omarchy shell is not running. The bar layout will be written to shell.json and applied at next login.")
                      : qsTr("The omarchy-shell command was not found. Only plugin files will be installed.")
                wrapMode: Text.Wrap
                color: theme.colors.yellow
            }

            // Plugin list.
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: "transparent"
                border.color: theme.colors.selection
                border.width: 1
                radius: theme.radius

                ListView {
                    id: pluginListView
                    anchors.fill: parent
                    anchors.margins: 1
                    clip: true
                    spacing: 0
                    model: win.pluginList
                    interactive: contentHeight > height

                    delegate: Item {
                        required property var modelData
                        required property int index
                        width: pluginListView.width
                        height: row.implicitHeight + 24

                        readonly property var pluginState: backend.pluginState[modelData.id] || ({})

                        RowLayout {
                            id: row
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            spacing: 14

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Label {
                                    text: modelData.name
                                    font.bold: true
                                    font.pixelSize: 15
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.description
                                    wrapMode: Text.Wrap
                                    opacity: 0.75
                                }
                            }

                            Label {
                                text: win.statusFor(pluginState)
                                font.pixelSize: 13
                                color: pluginState.installed ? theme.accent : theme.foreground
                                opacity: pluginState.installed ? 1.0 : 0.6
                                horizontalAlignment: Text.AlignRight
                            }
                        }

                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 1
                            color: theme.colors.selection
                            visible: index < win.pluginList.length - 1
                        }
                    }
                }
            }

            // What happened so far.
            ScrollView {
                Layout.fillWidth: true
                visible: backend.log.length > 0
                implicitHeight: 116
                clip: true

                TextArea {
                    readOnly: true
                    text: backend.log.join("\n")
                    font.family: "monospace"
                    font.pixelSize: 12
                    wrapMode: TextEdit.Wrap
                    color: theme.foreground
                    background: Rectangle {
                        color: "transparent"
                        border.color: theme.colors.selection
                        border.width: 1
                        radius: theme.radius
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Label {
                    objectName: "status"
                    Layout.fillWidth: true
                    text: backend.status.length > 0
                          ? backend.status
                          : qsTr("Ready to install.")
                    wrapMode: Text.Wrap
                    opacity: 0.85
                }

                Button {
                    id: quitButton
                    text: qsTr("Quit")
                    Material.roundedScale: theme.radius
                    focusPolicy: Qt.NoFocus
                    onClicked: Qt.quit()
                }

                Button {
                    id: installButton
                    objectName: "installButton"
                    text: backend.busy ? qsTr("Installing…") : qsTr("Install topbar plugins")
                    highlighted: true
                    enabled: !backend.busy
                    Material.roundedScale: theme.radius
                    focusPolicy: Qt.NoFocus
                    onClicked: backend.install()

                    contentItem: Label {
                        text: installButton.text
                        font: installButton.font
                        color: theme.accentForeground
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        opacity: installButton.enabled ? 1.0 : 0.6
                    }
                }
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: [
                    { keys: "Space", action: qsTr("Install the topbar plugins") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 64
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
