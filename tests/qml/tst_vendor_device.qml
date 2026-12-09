import QtQuick
import QtTest
import "../../src/qml/pages" as Pages
import "../../src/qml/style" as Style

TestCase {
    id: testCase
    name: "VendorDevicePage"
    when: windowShown
    width: 960
    height: 760

    Style.Theme { id: testTheme }

    QtObject {
        id: mockOemCenter
        property bool showVendorTab: true
        property string vendorTabTitle: "ASUS Device Center"
        property string vendorId: "asus"
        property bool busy: false
        property int refreshCalls: 0
        property var identity: ({
            canonicalVendorId: "asus",
            canonicalVendorName: "ASUS",
            sysVendorNormalized: "ASUS",
            productModel: "ROG Zephyrus G14",
            productFamily: "ROG",
            boardVendorNormalized: "ASUS",
            boardName: "GA402XV",
            biosVendor: "American Megatrends",
            biosVersion: "316",
            deviceClass: "laptop",
            detectionSource: "dmi_sysfs",
            detectionConfidence: "high"
        })
        property var activeProvider: ({
            providerId: "oem.asus",
            vendorId: "asus",
            displayName: "ASUS Device Center",
            status: "ready",
            activeKernelDriver: "asus_nb_wmi",
            statusSummary: "ASUS provider active via asus_nb_wmi.",
            missingDependencies: ["Optional community tool: supergfxctl"]
        })
        property var performanceProfile: ({
            status: "read_only",
            currentProfile: "balanced",
            availableProfiles: ["quiet", "balanced", "performance"],
            canControl: false,
            reason: "Read-only; power-profiles-daemon inactive."
        })
        property var batteryManagement: ({
            batteryPresent: true,
            chargeLimitStatus: "read_only",
            chargeEndThreshold: 80,
            protectionStatus: "unsupported",
            protectionMode: "",
            reason: "Read-only kernel threshold."
        })
        property var capabilities: [
            {
                id: "platform_performance_profile",
                label: "Platform Performance Profile",
                status: "read_only",
                currentValue: "balanced",
                source: "sysfs:/sys/firmware/acpi/platform_profile",
                reason: ""
            },
            {
                id: "rgb_lighting",
                label: "RGB / Aura Lighting",
                status: "unsupported",
                currentValue: "",
                source: "",
                reason: "No RGB sysfs interface detected."
            }
        ]
        property var tools: [
            {
                id: "asusctl",
                displayName: "asusctl (asus-linux)",
                installStatus: "installed",
                version: "6.0.12",
                serviceStatus: "active",
                compatibilityStatus: "compatible",
                compatibilityReason: "Vendor identity and kernel driver match."
            }
        ]
        property var packageRecommendations: []
        property var roStoreBoundary: ({
            available: false,
            status: "not_integrated",
            reason: "RO Store IPC contract is not yet integrated."
        })
        function refreshAsync(force) {
            ++refreshCalls;
        }
    }

    QtObject {
        id: mockDeviceManagement
        property string lastRequestedProfile: ""
        function setPowerProfile(profile) {
            lastRequestedProfile = profile;
        }
    }

    Component {
        id: vendorPageComp
        Pages.VendorDevicePage {
            anchors.fill: parent
            theme: testTheme
            active: true
            oemCenter: mockOemCenter
            deviceManagement: mockDeviceManagement
        }
    }

    function test_rendersVendorIdentityAndDisablesReadOnlyProfileControls() {
        const page = createTemporaryObject(vendorPageComp, testCase);
        verify(page);

        const title = findChild(page, "vendorPageTitle");
        verify(title);
        compare(title.text, "ASUS Device Center");

        const profileLabel = findChild(page, "vendorCurrentProfileLabel");
        verify(profileLabel);
        verify(profileLabel.text.includes("balanced"));

        // Performance profile is read_only (canControl === false), so control is disabled.
        verify(!page.canControlPerformanceProfile());

        // Switching to controllable mode enables safe existing control path.
        mockOemCenter.performanceProfile = {
            status: "supported",
            currentProfile: "balanced",
            availableProfiles: ["quiet", "balanced", "performance"],
            canControl: true,
            reason: "Managed via power-profiles-daemon."
        };
        verify(page.canControlPerformanceProfile());

        const batLabel = findChild(page, "vendorBatteryChargeLimitLabel");
        verify(batLabel);
        verify(batLabel.text.includes("80%"));

        const roNote = findChild(page, "vendorRoStoreNote");
        verify(roNote);
        verify(roNote.text.includes("not_integrated"));

        // Verify refresh button triggers async refresh without polling timers.
        waitForRendering(page);
        const refreshBtn = findChild(page, "vendorRefreshButton");
        verify(refreshBtn);
        const before = mockOemCenter.refreshCalls;
        refreshBtn.clicked();
        compare(mockOemCenter.refreshCalls, before + 1);
    }

    function test_unsupportedCapabilitiesAreNeverEnabledButtons() {
        const page = createTemporaryObject(vendorPageComp, testCase);
        verify(page);

        // With canControl === false, status labels reflect read_only / unsupported honestly.
        mockOemCenter.performanceProfile = {
            status: "unsupported",
            currentProfile: "",
            availableProfiles: [],
            canControl: false,
            reason: "Not supported on this platform."
        };
        verify(!page.canControlPerformanceProfile());
        compare(page.statusLabel("unsupported"), "Unsupported");
        compare(page.statusLabel("unavailable"), "Unavailable");
        compare(page.statusLabel("unknown"), "Unknown");
        compare(page.statusLabel("read_only"), "Read-Only");
    }
}
