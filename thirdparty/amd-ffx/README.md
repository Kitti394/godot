# AMD FidelityFX API headers (FSR 4)

- Upstream: https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK
- Commit: 7539ae8b6568ad29ed78a753404351daf3b5cca7
- License: MIT (see the header of each file)

Only the headers needed to call the upscaler are copied, from `Kits/FidelityFX/`.
The signed DLLs are not included; get them from the SDK release.

Local change: `api/include/dx12/ffx_api_dx12.h` calls `GetDesc` the MinGW way on MinGW (see the `GODOT` comments).
