# UI Visual Before/After Comparison

> Evidence paths under `build/` refer to local run outputs absent from the tracked repository. The recorded results and original paths are retained below.

First `d26e575` Release SHA-256 `cd943cff4369c2d8f2cfc81534f0936f15afe1ade11d628bb8ea6c238d16b29a`. Then `d0ebf74` Release SHA-256 `1d3e5ed227a1f87494fdae545939a1af339e481bbbe51e325bb8a4c71ce08701`. The same Qt capture probe in each match was used in the theme, logical window, scale and virtual hardware. Examples may vary because telemetry and clock is live. The special D-Bus addresses disable actual service control. The screenshots were taken from the working window rendering of Qt.

| Senaryo | Logical size and scale | About output | Theme, language and routes |
| --- | --- | --- | --- |
| Dark | 1280×800, %100 | 1280×800 | EN, all main routes, GPU and three Local AI sub-view, report dialog. |
| Light | 1280×800, %100 | 1280×800 | DE, the same route set. |
| Small | 1024×768, %100 | 1024×768 | TR, Reduced Motion, Overview/Drivers/Cooling/Power/AI/System Health. |
| 1080 | 1536×864, %125 | 1920×1080 | DE, Overview/Drivers/Cooling/Power/AI/Services. |
| 1440 | 1707×960, %150 | 2561×1440 | ES, Overview/AI/System Health/Settings. |
| 4K | 1920×1080, %200 | 3840×2160 | DE, Overview/Hardware/Telemetry/Cooling/AI/Settings. |
| Ultrawide | 3440×1440, %100 | 3440×1440 | ES, system theme, Overview/Drivers/Power/Ecosystem/Settings. |
| RTL | 1280×800, %100 | 1280×800 | DE, sentetik RTL, Overview/Drivers/Cooling/Settings. |

Records and full size PNGs are under `build/roc-rc-001/closure/visual/`. The same viewport and route were used per image in eight peered scenarios. When panel is possible in the scroll control set, the bottom set is separate for the location of page headers.

- Dark theme overall appearance (`../../build/roc-rc-001/closure/visual/comparisons/all-dark.png` )
- Useful examples (`../../build/roc-rc-001/closure/visual/comparisons/responsive.png`)
- System Health before and after ( `../../build/roc-rc-001/closure/visual/comparisons/diagnostics.png`)
- Cooling before and after (`../../build/roc-rc-001/closure/visual/comparisons/cooling.png`)
- Local AI hardware card before and after ( `../../build/roc-rc-001/closure/visual/comparisons/local-ai.png`)

1280×800 dark theme and 100% scale Overview, Cooling and Power content viewport **700 →752** logical pixels. List viewport with the local connection line added System Health **485 → 489**. The measured content of the condensed System Health list in the same scenario is 5.274 → 4.614 logical pixels. Measurements are the viewport results taken on the actual window. The exact card content depends on the provider status.

Watch the local control port area again with long translation and real device information. This set does not cover the restored/max switch, actual OEM cards, every popup status and physical window decorations. The opening view to the report is caught. Curve Studio and Cooling Wizard is covered by automatic fixture. The view on the approved device top and the end user is open to visual acceptance.

In Plasma Wayland, additional eight squares were taken with Qt software drawing. 1.470×849 enlarged and 1.280×800 restored window, System Health, Cooling Wizard, Curve Studio, MOK guide, theme menu and Local AI diagnostic preview were reviewed. The only read fan fixture was used in Curve Studio. Preview was opened with keyboard. The lower appearance of the first probe trials was stored, the corrected probe completed eight square with the output code 0. Physical screen, high refreshment and Orca are still open.

- Wayland comparison page ( `../../build/roc-rc-001/closure/visual/comparisons/wayland.png`)
- German Drivers status before and after ( `../../build/roc-rc-001/closure/visual/comparisons/drivers-top-de.png`)
- Power and GameMode before and after ( `../../build/roc-rc-001/closure/visual/comparisons/power-top-de.png` )
- Local AI toolbar before and after ( `../../build/roc-rc-001/closure/visual/comparisons/local-ai-top-de.png`)

Conditioned OEM route is also opened with ASUS fixture, which is read only in the same 1280×800 light German condition. Before the device and controls Capabilities and tools tabs, the endra images were reviewed. English fixture provider texts are marked test input. Physical OEM acceptance is separate. OEM is first/sonra (`../../build/roc-rc-001/closure/visual/comparisons/oem.png` )

## Local review

`./scripts/review-rc-ui.sh` opens the current `build/ro-control` binary in the insulated review environment under Wayland. Before available, the/sonra set shows the `d0ebf74` candidate, where the upper header is lifted. Changes on the trip1 closing are waiting and results feedback of Ro-Store actions. [Local review starter](../../scripts/review-rc-ui.sh)

The last local candidate was re-written in the upper position of the pages in the same dark theme and 1280×800 window. The old global status bar is seen on the left. On the right the System Overview and Drivers page headers start at the top of the window. Telemetry values come from live examples.

- Comparison of the last candidate (`../../build/roc-rc-001/local-integration/visual/before-after.png`)
- System Overview ( `../../build/roc-rc-001/closure/visual/top-before/dark/overview-dark.png`) · After System Overview ( `../../build/roc-rc-001/local-integration/visual/overview-final.png` )
- Drivers before ( `../../build/roc-rc-001/closure/visual/top-before/dark/drivers-dark.png`) · Drivers after ( `../../build/roc-rc-001/local-integration/visual/drivers-final.png` )
- RO-ASD Ecosystem (`../../build/roc-rc-001/local-integration/visual/ecosystem-final.png`) · Local AI (`../../build/roc-rc-001/local-integration/visual/local-ai-final.png`)
