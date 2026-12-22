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

// Why the control service did not set a fan; empty when it did.
function fanChangeFailure(code) {
    switch (code) {
    case "":
    case "ok":
    case undefined: return "";
    case "unauthorized": return qsTr("Permission was not given, so nothing was changed.");
    case "thermal_override_active": return qsTr("The graphics card is too hot, so its fan stays at full speed.");
    case "busy": return qsTr("Another change is still being made. Try again in a moment.");
    case "unsupported": return qsTr("This hardware does not allow the change.");
    case "invalid_argument": return qsTr("The hardware does not accept this value.");
    case "service_unavailable": return qsTr("The graphics card's temperature cannot be read right now, so its fan was not changed.");
    default: return qsTr("The driver refused the change.");
    }
}

// The service only knows the English names; a name that the user gave is kept.
function fanName(fan) {
    const name = fan?.name ?? "";
    switch (name) {
    case "CPU Fan": return qsTr("Processor fan");
    case "GPU Fan": return qsTr("Graphics card fan");
    case "Mid Fan": return qsTr("Middle fan");
    case "": case "System Fan": case "Chassis Airflow Fan": return qsTr("Case fan");
    }
    const card = fan.type === "GPU" ? /^(?:NVIDIA )?(?:GeForce )?(.+) Fan$/.exec(name) : null;
    return card ? qsTr("%1 fan").arg(card[1]) : name;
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

function gpuClass(code) {
    switch (code) {
    case "integrated": return qsTr("Integrated");
    case "discrete": return qsTr("Dedicated");
    case "virtual": return qsTr("Virtual");
    default: return "";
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

function bytes(value) {
    const amount = Number(value);
    if (value === undefined || value === null || !Number.isFinite(amount) || amount < 0)
        return "—";
    if (amount < 1024)
        return amount + " B";
    if (amount < 1024 * 1024)
        return number(amount / 1024, 1) + " KiB";
    if (amount < 1024 * 1024 * 1024)
        return number(amount / (1024 * 1024), 1) + " MiB";
    return number(amount / (1024 * 1024 * 1024), 2) + " GiB";
}

// Process states as in /proc/<pid>/stat, in words that need no manual.
function processState(code) {
    switch (code) {
    case "R": return qsTr("Running");
    case "S": case "I": case "P": return qsTr("Waiting");
    case "D": return qsTr("Waiting for a device");
    case "T": return qsTr("Paused");
    case "t": return qsTr("Paused by a debugger");
    case "Z": case "X": case "x": return qsTr("Finished");
    default: return qsTr("Unknown");
    }
}

// What the state means and what the user can do about it.
function processStateHelp(code) {
    switch (code) {
    case "R": return qsTr("It is using the processor at the moment.");
    case "S": case "I": case "P":
        return qsTr("This is normal. It uses no processor time now and wakes up when there is something to do.");
    case "D":
        return qsTr("It waits for a disk, a network drive or another device to answer. This usually takes a moment, and it cannot be ended until then. If it stays like this, check the device or restart the computer.");
    case "T":
        return qsTr("It was put on hold, for example with Ctrl+Z in a terminal. It keeps its memory but does nothing until you resume or end it.");
    case "t":
        return qsTr("A developer tool is examining it and lets it continue later.");
    case "Z": case "X": case "x":
        return qsTr("It has already ended and uses neither memory nor processor time. The entry disappears when the application that started it takes note or closes.");
    default: return qsTr("The system did not report a state.");
    }
}

// What a service is doing: ActiveState and SubState of systemd in plain words.
function serviceState(active, sub, bootState) {
    if ((sub ?? "").startsWith("auto-restart"))
        return qsTr("Keeps restarting");
    switch (active) {
    case "failed": return qsTr("Stopped with an error");
    case "active": return sub === "exited" ? qsTr("Finished its work") : qsTr("Running");
    case "reloading":
    case "refreshing": return qsTr("Running");
    case "activating": return qsTr("Starting");
    case "deactivating": return qsTr("Stopping");
    default: return (bootState ?? "").startsWith("masked") ? qsTr("Blocked") : qsTr("Off");
    }
}

// Why an action on a service did not lead to what was asked for.
function serviceProblem(action) {
    switch (action?.result) {
    case "crashed": return qsTr("It started, but then stopped with an error. Its log says why.");
    case "access_denied": return qsTr("Nothing was changed, because permission was not given.");
    case "job_failed":
        if (action.jobResult === "dependency")
            return qsTr("It could not be started, because another service it needs did not start.");
        return action.action === "stop" ? qsTr("It could not be stopped. Its log says why.")
                                        : qsTr("It could not be started. Its log says why.");
    case "not_found": return qsTr("This service is no longer installed.");
    case "disconnected":
    case "timeout": return qsTr("The system did not answer, so nothing was changed. Try again.");
    case "outcome_unknown": return qsTr("The system did not say whether it worked. The state shown is the current one.");
    case "unsupported_state": return qsTr("The system does not let this setting be changed.");
    case "verification_failed": return qsTr("The setting did not stay as you chose it. Try again.");
    case "provider_error": return qsTr("The system refused the request.");
    default: return "";
    }
}

// What the helper processes of a browser or a similar application do.
function processHelperRole(code) {
    switch (code) {
    case "content": return qsTr("Page or window content");
    case "graphics": return qsTr("Graphics");
    case "starter": return qsTr("Starts other processes");
    case "helper": return qsTr("Helper");
    case "crash": return qsTr("Crash reports");
    default: return "";
    }
}
