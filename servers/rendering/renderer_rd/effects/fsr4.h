/**************************************************************************/
/*  fsr4.h                                                                */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/

#pragma once

#include "core/math/vector2.h"
#include "core/math/vector2i.h"
#include "core/templates/rid.h"

namespace RendererRD {

class FSR4Context {
public:
	void *native = nullptr;
	bool reset = true; // Clear history on the first frame.

	~FSR4Context();
};

class FSR4Effect {
public:
	struct Parameters {
		FSR4Context *context = nullptr;
		Size2i internal_size;
		Size2i target_size;
		RID color;
		RID depth;
		RID velocity;
		RID output;
		float z_near = 0.0f;
		float z_far = 0.0f;
		float fovy_radians = 0.0f;
		Vector2 jitter;
		float delta_time = 0.0f; // Seconds.
		float sharpness = 0.0f;
	};

	// False unless running on D3D12 with the FidelityFX DLLs next to the executable.
	static bool is_available();

	// Returns nullptr on failure.
	FSR4Context *create_context(Size2i p_internal_size, Size2i p_target_size);
	void upscale(const Parameters &p_params);
};

} // namespace RendererRD
