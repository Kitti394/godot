/**************************************************************************/
/*  fsr4_d3d12.cpp                                                        */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/

#include "fsr4_d3d12.h"

#include "rendering_device_driver_d3d12.h"

#include "core/config/engine.h"
#include "core/os/os.h"
#include "core/templates/local_vector.h"
#include "servers/rendering/renderer_rd/effects/fsr4_backend.h"

#include <thirdparty/amd-ffx/api/include/dx12/ffx_api_dx12.h>
#include <thirdparty/amd-ffx/upscalers/include/ffx_upscale.h>

namespace {

struct Context {
	ffxContext handle = nullptr;
	uint64_t retired_frame = 0;
};

// Larger than the number of frames the GPU can have in flight.
static constexpr uint64_t RETIRE_DELAY_FRAMES = 8;

static struct {
	bool load_attempted = false;
	HMODULE module = nullptr;
	PfnFfxCreateContext create = nullptr;
	PfnFfxDestroyContext destroy = nullptr;
	PfnFfxDispatch dispatch = nullptr;
} api;

static LocalVector<Context *> retired;

static bool _load() {
	if (!api.load_attempted) {
		api.load_attempted = true;

		// Load by absolute path so the DLL search order cannot pick up another file.
		String path = OS::get_singleton()->get_executable_path().get_base_dir().path_join("amd_fidelityfx_loader_dx12.dll");
		api.module = LoadLibraryExW((LPCWSTR)path.replace("/", "\\").utf16().get_data(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
		if (api.module) {
			api.create = (PfnFfxCreateContext)(void *)GetProcAddress(api.module, "ffxCreateContext");
			api.destroy = (PfnFfxDestroyContext)(void *)GetProcAddress(api.module, "ffxDestroyContext");
			api.dispatch = (PfnFfxDispatch)(void *)GetProcAddress(api.module, "ffxDispatch");
		}
	}
	return api.create && api.destroy && api.dispatch;
}

static void _destroy(Context *p_context) {
	if (p_context->handle) {
		api.destroy(&p_context->handle, nullptr);
	}
	memdelete(p_context);
}

static void _collect_retired() {
	const uint64_t frame = Engine::get_singleton()->get_frames_drawn();
	for (uint32_t i = 0; i < retired.size();) {
		if (frame > retired[i]->retired_frame + RETIRE_DELAY_FRAMES) {
			_destroy(retired[i]);
			retired.remove_at_unordered(i);
		} else {
			i++;
		}
	}
}

class FSR4BackendD3D12 : public FSR4Backend {
public:
	RenderingDeviceDriverD3D12 *driver = nullptr;
	ID3D12Device *device = nullptr;

	virtual bool is_available() override { return _load(); }
	virtual void *context_create(Size2i p_render_size, Size2i p_target_size) override;
	virtual void context_free(void *p_context) override;
	virtual void dispatch(RDD::CommandBufferID p_command_buffer, void *p_context, const DispatchParams &p_params) override;
};

void *FSR4BackendD3D12::context_create(Size2i p_render_size, Size2i p_target_size) {
	ERR_FAIL_COND_V(!_load(), nullptr);
	_collect_retired();

	ffxCreateBackendDX12Desc backend = {};
	backend.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12;
	backend.device = device;

	ffxCreateContextDescUpscaleVersion version = {};
	version.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION;
	version.header.pNext = &backend.header;
	version.version = FFX_UPSCALER_VERSION;

	ffxCreateContextDescUpscale desc = {};
	desc.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
	desc.header.pNext = &version.header;
	// Godot renders linear HDR color and uses reverse-Z depth.
	desc.flags = FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE | FFX_UPSCALE_ENABLE_DEPTH_INVERTED | FFX_UPSCALE_ENABLE_AUTO_EXPOSURE;
	desc.maxRenderSize = { (uint32_t)p_render_size.x, (uint32_t)p_render_size.y };
	desc.maxUpscaleSize = { (uint32_t)p_target_size.x, (uint32_t)p_target_size.y };

	Context *context = memnew(Context);
	print_line("FSR4: create begin");
	ffxReturnCode_t result = api.create(&context->handle, &desc.header, nullptr);
	print_line("FSR4: create end ", (int64_t)result);
	if (result != FFX_API_RETURN_OK) {
		memdelete(context);
		ERR_FAIL_V_MSG(nullptr, vformat("FSR 4: ffxCreateContext failed with code %d.", (int64_t)result));
	}
	return context;
}

void FSR4BackendD3D12::context_free(void *p_context) {
	if (p_context) {
		Context *context = static_cast<Context *>(p_context);
		context->retired_frame = Engine::get_singleton()->get_frames_drawn();
		retired.push_back(context);
	}
}

void FSR4BackendD3D12::dispatch(RDD::CommandBufferID p_command_buffer, void *p_context, const DispatchParams &p_params) {
	const RDD::TextureID inputs[3] = { p_params.color, p_params.depth, p_params.velocity };
	ID3D12GraphicsCommandList *cmd_list = driver->external_work_begin(p_command_buffer, VectorView<RDD::TextureID>(inputs, 3), p_params.output);

	auto resource = [&](RDD::TextureID p_texture, uint32_t p_state) {
		ID3D12Resource *d3d_resource = reinterpret_cast<ID3D12Resource *>(driver->get_resource_native_handle(RDD::DRIVER_RESOURCE_TEXTURE, p_texture));
		return ffxApiGetResourceDX12(d3d_resource, p_state);
	};

	ffxDispatchDescUpscale desc = {};
	desc.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
	desc.commandList = cmd_list;
	desc.color = resource(p_params.color, FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ);
	desc.depth = resource(p_params.depth, FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ);
	desc.motionVectors = resource(p_params.velocity, FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ);
	desc.output = resource(p_params.output, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
	desc.jitterOffset = { (float)p_params.jitter.x, (float)p_params.jitter.y };
	// Godot stores motion vectors in UV space.
	desc.motionVectorScale = { (float)p_params.render_size.x, (float)p_params.render_size.y };
	desc.renderSize = { (uint32_t)p_params.render_size.x, (uint32_t)p_params.render_size.y };
	desc.upscaleSize = { (uint32_t)p_params.target_size.x, (uint32_t)p_params.target_size.y };
	desc.enableSharpening = p_params.sharpness > 1e-6f;
	desc.sharpness = p_params.sharpness;
	desc.frameTimeDelta = p_params.delta_time_ms;
	desc.preExposure = 1.0f;
	desc.reset = p_params.reset;
	desc.cameraNear = p_params.z_near;
	desc.cameraFar = p_params.z_far;
	desc.cameraFovAngleVertical = p_params.fovy_radians;
	desc.viewSpaceToMetersFactor = 1.0f;

	// ffxReturnCode_t result = api.dispatch(&static_cast<Context *>(p_context)->handle, &desc.header);
	static int log_count = 0;
	const bool log = log_count++ < 3;
	if (log) {
		print_line("FSR4: dispatch begin");
	}
	ffxReturnCode_t result = api.dispatch(&static_cast<Context *>(p_context)->handle, &desc.header);
	if (log) {
		print_line("FSR4: dispatch end ", (int64_t)result);
	}

	// FidelityFX changes the command list's pipeline and descriptor heaps.
	driver->external_work_end(p_command_buffer);

	if (result != FFX_API_RETURN_OK) {
		ERR_PRINT_ONCE(vformat("FSR 4: ffxDispatch failed with code %d.", (int64_t)result));
	}
}

static FSR4BackendD3D12 fsr4_backend;

} // namespace

void fsr4_d3d12_register(RenderingDeviceDriverD3D12 *p_driver, void *p_d3d12_device) {
	fsr4_backend.driver = p_driver;
	fsr4_backend.device = static_cast<ID3D12Device *>(p_d3d12_device);
	FSR4Backend::singleton = &fsr4_backend;
}

void fsr4_d3d12_unregister() {
	if (FSR4Backend::singleton != &fsr4_backend) {
		return;
	}
	for (Context *context : retired) {
		_destroy(context);
	}
	retired.clear();
	FSR4Backend::singleton = nullptr;
}
