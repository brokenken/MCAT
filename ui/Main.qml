import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtCore
import "ConnectionQuality.js" as Quality

ApplicationWindow {
    id: win
    visible: true
    width: (mcat.android || qmlSmokeMobile) ? 440 : 1000
    height: 780
    minimumWidth: (mcat.android || qmlSmokeMobile) ? 0 : 520
    minimumHeight: mcat.android ? 0 : 580
    title: "MCAT " + Qt.application.version
    color: appearance.backgroundColor
    Material.theme: Material.Dark
    Material.accent: appearance.accentColor
    property color panel: appearance.panelColor
    readonly property color muted: "#C3BBD9"
    readonly property color outline: Qt.tint(panel, "#25FFFFFF")
    readonly property color chrome: Qt.darker(appearance.backgroundColor, 1.12)
    readonly property color selection: Qt.tint(panel, Qt.alpha(appearance.accentColor, 0.32))
    readonly property color statusColor: mcat.online ? "#73E5AC"
        : mcat.reconnectGuardActive || mcat.busy ? "#FFD18D" : muted
    readonly property string connectionStatus: mcat.online ? "Подключено"
        : mcat.reconnectGuardActive ? "Трафик вне VPN заблокирован"
        : mcat.busy ? "Соединение не подтверждено" : "Отключено"
    readonly property color connectionColor: Quality.color(mcat.online, mcat.probeLatencyMs)
    readonly property var sections: ["Главная", "Профили", "Маршрутизация", "Подписки", "Настройки", "Журнал"]
    readonly property var navigationIcons: ["home", "layers", "route", "key", "settings", "journal"]
    readonly property var backend: mcat
    readonly property var updateService: updater
    readonly property string defaultRepository: releaseRepository
    property alias appearance: appearanceSettings
    property alias dialogs: dialogsObject
    property alias trafficHistory: traffic

    function navigate(index) {
        tab = index
    }

    Material.background: appearance.backgroundColor
    Material.foreground: "#F5F3FF"
    background: Rectangle {
        gradient: Gradient {
            GradientStop { position: 0; color: win.appearance.backgroundColor }
            GradientStop { position: 0.47; color: Qt.tint(win.appearance.backgroundColor, Qt.alpha(win.appearance.accentColor, 0.07)) }
            GradientStop { position: 1; color: win.appearance.backgroundColor }
        }
    }
    Settings {
        id: appearanceSettings
        category: "interface"
        property color backgroundColor: "#17102D"
        property color panelColor: "#2B1D50"
        property color accentColor: "#8B5CF6"
        property bool purpleThemeMigrated: false
        property bool referenceThemeMigrated: false
        property bool mascotAnimation: !qmlSmokeTest
        property string repository: releaseRepository
    }
    Component.onCompleted: Qt.callLater(function () {
        if (!appearance.purpleThemeMigrated) {
            // Migrate only the old default palette, not user custom colours.
            if (appearance.backgroundColor.toString().toLowerCase() === "#10141e") appearance.backgroundColor = "#17102D"
            if (appearance.panelColor.toString().toLowerCase() === "#1c2331") appearance.panelColor = "#2B1D50"
            if (appearance.accentColor.toString().toLowerCase() === "#9aafff") appearance.accentColor = "#8B5CF6"
            appearance.purpleThemeMigrated = true
        }
        if (!appearance.referenceThemeMigrated) {
            // Upgrade the previous stock palette; retain intentionally customised colours.
            if (appearance.backgroundColor.toString().toLowerCase() === "#1e1b2e") appearance.backgroundColor = "#17102D"
            if (appearance.panelColor.toString().toLowerCase() === "#2c2045") appearance.panelColor = "#2B1D50"
            appearance.referenceThemeMigrated = true
        }
        if (!qmlSmokeTest) updater.check(appearance.repository.trim() || releaseRepository)
    })
    property int tab: 0
    onClosing: function (event) {
        if (!mcat.android) mcat.stop()
    }
    TrafficHistory {
        id: traffic; backend: win.backend
    }
    AppDialogs {
        id: dialogsObject; ui: win
    }
    Loader {
        anchors.fill: parent
        sourceComponent: (win.backend.android || qmlSmokeMobile) ? androidLayout : windowsLayout
    }
    Component { id: windowsLayout; WindowsShell { ui: win } }
    Component { id: androidLayout; AndroidShell { ui: win } }
}
