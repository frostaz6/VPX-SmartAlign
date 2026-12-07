# VPX SmartAlign — 0.1 development preview

A small Windows x64 VPX BGFX plugin for a custom physical cabinet with both VR controllers in a fixed dock, including a rear-right dock. Based on Ghostie's DockAlign (MIT; original license retained).

## What it does

* Uses two fresh OpenXR grip positions to infer a physical lockbar center, orientation, elevation and width. The controller holders need not be beside the flippers or at equal heights.
* Averages 300 ms of stable tracked positions and checks the measured horizontal separation and signed height difference against the saved dock profile.
* Supplies synthetic lockbar endpoints to VPX's own controller calibration. VPX determines uniform table scale from width and its table geometry; depth and playfield slope are not independently scaled.
* Optional one-shot automatic alignment during the first 30 seconds of an OpenXR instance; manual retry with a Pinscape keyboard button or left thumbstick click. Locks after delivering a complete pair. Uses a Windows confirmation beep and a local log.
* No resident app, launcher, hardware presets, nudge or plunger configuration, update checker or telemetry.

## Build

Windows 64-bit, LLVM-MinGW clang x64 (UCRT), .NET Framework 4 compiler, and the OpenXR headers in VPX's third-party/include or Khronos OpenXR SDK source include directory (must contain openxr/openxr_loader_negotiation.h).

    powershell -ExecutionPolicy Bypass -File source/Build.ps1 -Compiler C:\path\to\clang.exe -OpenXRInclude C:\path\to\include

The build runs the portable geometry checks and generates dist/SmartAlign.exe plus the native plugin and layer.

## Setup

1. Close VPX. Run SmartAlign.exe from dist; select VPinballX_BGFX64.exe and the matching VPX INI (default is the 10.8 profile). Disable original DockAlign first.
2. Measure the physical lockbar width and the horizontal separation of the left and right controller **grip origins** when seated, not the outside edges. Enter right grip height minus left grip height.
3. Determine the yaw from the projected left-to-right dock baseline to the physical lockbar's left-to-right axis. Positive rotates the baseline from +X toward +Z in OpenXR (clockwise on a top view with +Z down). Enter -180 to +180 degrees.
4. Measure the offset from the midpoint of the two grip origins to the lockbar center, in cabinet axes: right positive, forward away from the player positive, up positive. For a rear-right dock, right and forward are usually negative. Example values are NOT measurements of your cabinet.
5. Install/save. First test with automatic alignment off: enter VR, wake and dock both controllers, look at them, then press the cabinet alignment button or click left stick. Enable automatic alignment after confirming fit. A newer VPX binary needs explicit trial consent.
6. View log in the utility if tracking fails. A manual alignment attempt with both controllers tracked logs their measured horizontal spacing and signed height difference, even if the profile does not match. The plugin does not silently reuse an old pose. Disable in the utility or VPX plugin settings; restore the original INI backup to reverse global scale/binding changes.

## Pinscape cabinet button

The setup utility defaults to Numpad 5 for SmartAlign and Numpad 0 for traditional headset recentering, so an existing Pinscape Numpad 5 button needs no firmware change. Select the reversed pair if preferred. Numpad 8 and 2 retain the normal VPX height controls. Use the numeric keypad scancodes, not the top-row number keys.

The default resulting VPX 10.8 INI entries are:

    [Input]
    Mapping.VRControllerCalibration = OpenXR;12 | Key;93
    Mapping.VRCenter = Key;98

The OpenXR binding is required for the layer to end VPX's calibration toggle after the stable pair is delivered. Press and release the cabinet button once; do not hold it while aligning. The installer preserves other alternative bindings, refuses conflicting keypad or left-stick mappings, and backs up the INI. If per-table settings override global mappings, adjust those in VPX as well. Disabling the plugin alone leaves the selected mappings; restore the backup to revert them.

## Limitations and next milestones

This is a first source preview, not a headset-validated release. The inherited adapter targets VPX 10.8.1 BGFX build 5436; later compatible-looking builds require opt-in. SmartAlign changes the adapter and needs fresh Windows/runtime testing even on that build. The left stick click must be reserved for VPX controller calibration; the installer rejects conflicts in the selected INI, but per-table overrides can still interfere. The automatic attempt is per OpenXR instance, not necessarily per table if VPX reuses its instance.

Two controller positions alone cannot prove the controllers are in the dock. Short baselines amplify yaw error; do not enable auto until manual alignment is reliable. Controller-orientation fusion, single-controller fallback, a point-capture calibration wizard and per-table geometry compensation are planned, not implemented. Controllers may sleep or lose tracking when occluded. No exact cabinet dimensions are assumed.

The installer only changes SmartAlign enable, VR controller and headset calibration bindings, lockbar width and the two controller calibration settings. It backs up the selected INI. It does not remap flippers or modify cabinet controls, tables or hardware. The layer retains the upstream process-local Virtual Desktop compatibility-layer exclusion; real runtime behavior must be tested.

## Credits

Derived from [Ghostie's VPX DockAlign](https://github.com/GhostieVR/Ghosties-VPX-DockAlign). See LICENSE for original MIT copyright and permission.
