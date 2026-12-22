/**************************************************************************/
/*  fsr4_d3d12.h                                                          */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/

#pragma once

class RenderingDeviceDriverD3D12;

// AMD FSR Upscaling (FSR 4) through the FidelityFX API.
void fsr4_d3d12_register(RenderingDeviceDriverD3D12 *p_driver, void *p_d3d12_device);
// Destroys all FSR 4 contexts that are still pending. The GPU must be idle.
void fsr4_d3d12_unregister();
