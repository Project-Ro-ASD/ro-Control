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

function firmwareProvider(code) {
    switch (code) {
    case "not_installed": return qsTr("The firmware update service is not installed.");
    case "bus_unavailable":
    case "unavailable": return qsTr("The firmware update service is unavailable.");
    case "access_denied": return qsTr("Permission to read firmware information was denied.");
    case "error": return qsTr("Could not read the firmware inventory.");
    default: return qsTr("The firmware update service status could not be verified.");
    }
}

function firmwareEligibility(code) {
    switch (code) {
    case "eligible": return qsTr("The update candidate meets the reported requirements.");
    case "blocked_ac_power": return qsTr("Connect AC power before updating.");
    case "blocked_battery_threshold": return qsTr("Charge the battery before updating.");
    case "blocked_device_locked": return qsTr("The device firmware is locked.");
    case "blocked_device_problem": return qsTr("The device reported a condition that prevents updating.");
    case "read_only_device": return qsTr("Firmware updates are not supported for this device through this service.");
    case "no_update_available": return qsTr("No update candidate was found.");
    default: return qsTr("Update eligibility could not be verified.");
    }
}

function firmwarePower(code) {
    switch (code) {
    case "not_required": return qsTr("Not required");
    case "satisfied": return label("satisfied");
    case "unsatisfied": return qsTr("Requirement not met");
    default: return label("unknown");
    }
}

function firmwareUpdateState(code) {
    switch (code) {
    case "pending": return qsTr("A firmware update is pending.");
    case "success": return qsTr("The device reports a successful firmware update.");
    case "failed": return qsTr("The device reports a failed firmware update.");
    case "failed-transient": return qsTr("The device reports a temporary firmware update failure.");
    case "needs-reboot": return qsTr("Restart to complete the firmware update.");
    default: return qsTr("The firmware update status could not be verified.");
    }
}
