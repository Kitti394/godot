/**************************************************************************/
/*  fsr4_backend.h                                                        */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/

#pragma once

#include "core/math/vector2.h"
#include "core/math/vector2i.h"
#include "servers/rendering/rendering_device_driver.h"

class FSR4Backend {
public:
	struct DispatchParams {
		RDD::TextureID color;
		RDD::TextureID depth;
		RDD::TextureID velocity;
		RDD::TextureID output;
		Size2i render_size;
		Size2i target_size;
		Vector2 jitter; // In render pixels.
		float z_near = 0.0f;
		float z_far = 0.0f;
		float fovy_radians = 0.0f;
		float delta_time_ms = 0.0f;
		float sharpness = 0.0f;
		bool reset = false;
	};

	// Set by the rendering driver that supports FSR 4, null otherwise.
	static inline FSR4Backend *singleton = nullptr;

	// True if the FidelityFX loader DLL could be loaded.
	virtual bool is_available() = 0;
	// Returns nullptr on failure.
	virtual void *context_create(Size2i p_render_size, Size2i p_target_size) = 0;
	// Destruction is deferred until the GPU can no longer be using the context.
	virtual void context_free(void *p_context) = 0;
	// Must be called from a RenderingDevice driver callback.
	virtual void dispatch(RDD::CommandBufferID p_command_buffer, void *p_context, const DispatchParams &p_params) = 0;

	virtual ~FSR4Backend() {}
};
