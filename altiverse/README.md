# Altiverse by ECHOSCAPE

**Altiverse** is the MPC-SDK build of Multiverse with a **code-drawn neon pedalboard skin**: the same six-slot Zoom MultiStomp-style chain, drawn entirely from code, as a fallback in case Multiverse's skin doesn't load on the MPC.

![PERFORM](previews/Altiverse_PERFORM_preview.png)
![EDIT](previews/Altiverse_EDIT_preview.png)

## Downloads (version 1.0.0)

- [`ECHOSCAPE-Altiverse-v1.0.0-MPC-Gen1.zip`](dist/ECHOSCAPE-Altiverse-v1.0.0-MPC-Gen1.zip): MPC Live, Live II, One, One+, X, X SE, Key 61/37, Force (32-bit)
- [`ECHOSCAPE-Altiverse-v1.0.0-MPC-Gen2.zip`](dist/ECHOSCAPE-Altiverse-v1.0.0-MPC-Gen2.zip): MPC Live III, MPC XL and later (64-bit)
- [`ECHOSCAPE-Altiverse-v1.0.0-Windows-VST3.zip`](dist/ECHOSCAPE-Altiverse-v1.0.0-Windows-VST3.zip): Windows 64-bit VST3
- [`ECHOSCAPE-Altiverse-v1.0.0-Windows-CLAP.zip`](dist/ECHOSCAPE-Altiverse-v1.0.0-Windows-CLAP.zip): Windows 64-bit CLAP

Your own Zoom `.ZDL`/`.ZD2` effects and patches go in the plugin's `Content/Effects` and `Content/Patches` folders (see the README.txt in each); none are bundled.

## Build (MPC Plugin SDK 1.2)

```
python3 skin/build_skins.py --sdk <path-to-sdk>
python3 tools/build.py "plugins/Altiverse" --target all
```

`EFFECTS.md` lists every effect, its knobs and its model.

---
ECHOSCAPE · [thumpermusic.us](https://www.thumpermusic.us)
