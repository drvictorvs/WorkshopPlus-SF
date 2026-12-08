# Vendored SDK headers

## OSF Settings

Unchanged copies of the [OSF Settings](https://github.com/ozooma10/osf-settings) SDK headers from `sdk/` at commit `1a857dbab19815b0a86c47b217cb8ac1146c8ce4` (GPL-3.0 with a modding exception; see that repository's `LICENSE` and `EXCEPTIONS`). They match the copies OSF UI vendors for its OSF Settings 1.0.0 pairing.

| Header | ABI |
| --- | --- |
| `OSFSettings.h` | settings 1.0 (values, hotkeys) |
| `OSFSettings_Diagnostics.h` | diagnostics 1.0 (Mod Issues) |

The plugin only uses them if `OSFSettings.dll` is loaded; without it, the plugin reads its INI.

## OSF UI

An unchanged copy of [OSF UI](https://github.com/ozooma10/osf-ui)'s `sdk/OSFUI.h` at tag `v2.0.0` (commit `c3d20db7e6549677f2426f9cf160d34abb8e9589`; GPL-3.0 with additional permissions, see that repository's `LICENSE` and `EXCEPTIONS`): native API 2.0, for the kept markers menu. The plugin only uses it if `OSFUI.dll` is loaded.

Copy the headers unchanged when updating.
