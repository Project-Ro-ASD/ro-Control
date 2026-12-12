.pragma library

function label(code) {
    switch (code) {
    case "connected": return qsTr("Connected");
    case "connecting": return qsTr("Connecting");
    case "reconnecting": return qsTr("Reconnecting");
    case "loading":
    case "idle": return qsTr("Waiting for data");
    case "empty": return qsTr("No services reported");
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
    case "supported": return qsTr("Supported");
    case "limited": return qsTr("Limited");
    case "accessible": return qsTr("Accessible");
    case "available": return qsTr("Available (Unverified)");
    case "verified_ready": return qsTr("Verified Ready");
    case "not_detected": return qsTr("Not Detected");
    case "dependencies_missing": return qsTr("Dependencies Missing");
    case "enabled": return qsTr("Enabled");
    case "disabled": return qsTr("Disabled");
    case "not_found": return qsTr("Not found");
    case "unknown": return qsTr("Unknown");
    case "degraded": return qsTr("Limited availability");
    case "protocol_incompatible":
    case "incompatible_contract": return qsTr("Incompatible protocol");
    default: return qsTr("Could not verify");
    }
}

function profile(code) {
    switch (code) {
    case "power-saver": return qsTr("Power saver");
    case "quiet": return qsTr("Quiet");
    case "balanced": return qsTr("Balanced");
    case "performance": return qsTr("Performance");
    default: return label("unavailable");
    }
}

function integration(code) {
    return code === "missing" ? qsTr("Not found") : label(code);
}

function secureBoot(code) {
    switch (code) {
    case "enabled": return qsTr("Enabled");
    case "disabled": return qsTr("Disabled");
    default: return qsTr("Unknown");
    }
}

function number(value, decimals) {
    return Number.isFinite(value) ? value.toLocaleString(Qt.locale(), "f", decimals) : "—";
}

function percent(value, decimals) {
    return Number.isFinite(value) ? qsTr("%1%").arg(number(value, decimals)) : "—";
}

function measurement(value, unit, decimals) {
    if (!Number.isFinite(value))
        return "—";
    if (unit === "%")
        return percent(value, decimals);
    const formatted = number(value, decimals);
    return unit ? qsTr("%1 %2").arg(formatted).arg(unit) : formatted;
}
