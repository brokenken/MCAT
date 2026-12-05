import QtQuick
import QtQuick.Layouts

StackLayout {
    id: stack
    required property var ui
    currentIndex: ui.tab
    Layout.fillWidth: true
    Layout.fillHeight: true
    HomePage { ui: stack.ui }
    ProfilesPage { ui: stack.ui }
    RoutingPage { ui: stack.ui }
    SubscriptionPage { ui: stack.ui }
    SettingsPage { ui: stack.ui }
    JournalPage { ui: stack.ui }
    Connections { target: stack.ui; function onTabChanged() { fade.restart() } }
    NumberAnimation { id: fade; target: stack; property: "opacity"; from: 0.65; to: 1; duration: 150 }
}
