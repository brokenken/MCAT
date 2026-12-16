import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

SectionPanel {
    id: checks
    required property bool allProfiles
    readonly property var backend: ui.backend
    readonly property bool testAll: allProfiles || backend.selected === 0
    heading: "Проверка маршрута"

    SectionNote {
        ui: checks.ui
        text: "TCP идёт к серверам напрямую. HTTPS проходит через Xray без TUN."
    }
    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 8
        ActionButton {
            ui: checks.ui
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            leftPadding: 6
            rightPadding: 6
            text: checks.backend.checkingEndpoints ? "Проверяем TCP…" : "Проверить TCP"
            enabled: !checks.backend.busy && !checks.backend.checkingEndpoints && checks.backend.profiles.length > 0
            onClicked: checks.backend.checkEndpoints()
        }
        ActionButton {
            ui: checks.ui
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            leftPadding: 6
            rightPadding: 6
            text: checks.backend.checkingRoutes ? "Отменить HTTPS" : "Проверить HTTPS"
            enabled: !checks.backend.busy && !checks.backend.subscriptionBusy && checks.backend.profiles.length > 0
            onClicked: {
                if (checks.backend.checkingRoutes)
                    checks.backend.cancelRouteChecks()
                else
                    checks.backend.checkRoutes(checks.testAll ? -1 : checks.backend.selected - 1)
            }
        }
    }
    SectionNote {
        ui: checks.ui
        text: checks.backend.busy ? "Для проверки профилей отключите VPN."
            : checks.backend.checkingRoutes && checks.backend.android ? "После отмены текущий запрос завершится."
            : checks.testAll ? "HTTPS: все профили по очереди." : "HTTPS: только выбранный профиль."
    }
}
