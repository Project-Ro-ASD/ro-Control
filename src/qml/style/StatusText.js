.pragma library

function label(code) {
    switch (code) {
    case "loading":
    case "idle": return qsTr("Waiting for data");
    case "missing": return qsTr("No sample");
    case "stale": return qsTr("Data is stale");
    case "suspended": return qsTr("Device asleep");
    case "satisfied": return qsTr("Requirement met");
    case "launch_app_only": return qsTr("App launch only");
    case "package_handoff_supported": return qsTr("Package handoff supported");
    case "not_installed": return qsTr("Not installed");
    case "not_applicable": return qsTr("Not applicable");
    case "unavailable":
    case "temporarily_unavailable": return qsTr("Unavailable");
    case "permission_required":
    case "access_denied": return qsTr("Permission required");
    case "hardware_unsupported": return qsTr("Unsupported hardware");
    case "unsupported": return qsTr("Not supported");
    case "no_matching_hardware": return qsTr("No matching hardware");
    case "disconnected": return qsTr("Connection lost");
    case "error":
    case "failed": return qsTr("Could not complete");
    case "installed_not_running": return qsTr("Installed, service inactive");
    case "installed": return qsTr("Installed");
    case "degraded": return qsTr("Limited availability");
    case "protocol_incompatible":
    case "incompatible_contract": return qsTr("Incompatible protocol");
    default: return qsTr("Could not verify");
    }
}

function profile(code) {
    switch (code) {
    case "power-saver": return qsTr("Power saver");
    case "balanced": return qsTr("Balanced");
    case "performance": return qsTr("Performance");
    default: return label("unavailable");
    }
}
