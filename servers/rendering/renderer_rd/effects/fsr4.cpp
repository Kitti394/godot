/**************************************************************************/
/*  fsr4.cpp                                                              */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/

#include "fsr4.h"

#include "fsr4_backend.h"
#include "servers/rendering/rendering_device.h"

namespace RendererRD {

struct FSR4CallbackArgs {
	void *context = nullptr;
	FSR4Backend::DispatchParams params;
};

static void _fsr4_callback(RenderingDeviceDriver *p_driver, RDD::CommandBufferID p_command_buffer, void *p_userdata) {
	FSR4CallbackArgs *args = static_cast<FSR4CallbackArgs *>(p_userdata);
	if (FSR4Backend::singleton) {
		FSR4Backend::singleton->dispatch(p_command_buffer, args->context, args->params);
	}
	memdelete(args);
}

FSR4Context::~FSR4Context() {
	if (FSR4Backend::singleton) {
		FSR4Backend::singleton->context_free(native);
	}
}

bool FSR4Effect::is_available() {
	return FSR4Backend::singleton && FSR4Backend::singleton->is_available();
}

FSR4Context *FSR4Effect::create_context(Size2i p_internal_size, Size2i p_target_size) {
	if (!is_available()) {
		return nullptr;
	}
	void *native = FSR4Backend::singleton->context_create(p_internal_size, p_target_size);
	if (!native) {
		return nullptr;
	}
	FSR4Context *context = memnew(FSR4Context);
	context->native = native;
	return context;
}

void FSR4Effect::upscale(const Parameters &p_params) {
	ERR_FAIL_NULL(p_params.context);
	RenderingDevice *rd = RD::get_singleton();

	FSR4CallbackArgs *args = memnew(FSR4CallbackArgs);
	args->context = p_params.context->native;
	args->params.color = rd->texture_get_driver_id(p_params.color);
	args->params.depth = rd->texture_get_driver_id(p_params.depth);
	args->params.velocity = rd->texture_get_driver_id(p_params.velocity);
	args->params.output = rd->texture_get_driver_id(p_params.output);
	args->params.render_size = p_params.internal_size;
	args->params.target_size = p_params.target_size;
	args->params.jitter = p_params.jitter;
	args->params.z_near = p_params.z_near;
	args->params.z_far = p_params.z_far;
	args->params.fovy_radians = p_params.fovy_radians;
	args->params.delta_time_ms = p_params.delta_time * 1000.0f;
	args->params.sharpness = p_params.sharpness;
	args->params.reset = p_params.context->reset;
	p_params.context->reset = false;

	const RID textures[4] = { p_params.color, p_params.depth, p_params.velocity, p_params.output };
	RD::CallbackResource resources[4];
	for (int i = 0; i < 4; i++) {
		resources[i].rid = textures[i];
		resources[i].usage = RD::CALLBACK_RESOURCE_USAGE_TEXTURE_SAMPLE;
	}
	resources[3].usage = RD::CALLBACK_RESOURCE_USAGE_STORAGE_IMAGE_READ_WRITE; // Output.

	if (rd->driver_callback_add(_fsr4_callback, args, VectorView<RD::CallbackResource>(resources, 4)) != OK) {
		memdelete(args);
	}
}

} // namespace RendererRD
