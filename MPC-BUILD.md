# Building Multiverse for MPC standalone

MPC standalone plugins (Gen 1 and Gen 2 hardware) can only be built with Akai's MPC plugin SDK and its toolchain.
That SDK isn't public, so GitHub's build machines can't produce these. Build them on your machine:

1. Open the SDK's plugin project template.
2. Add `Source/PluginProcessor.cpp` and `Source/PluginEditor.cpp`, and add `Source/` and `Source/dsp/` as include paths.
3. Select the SDK's Gen 1 target, build, and zip the output as `Multiverse-vX.Y.Z-MPC-Gen1.zip`.
4. Select the Gen 2 target, build, and zip it as `Multiverse-vX.Y.Z-MPC-Gen2.zip`.
5. Upload both zips to the GitHub Release that the Windows build created for the same tag.

The DSP in `Source/dsp/` is plain C++17 with no OS calls, so the same code builds for every target.
