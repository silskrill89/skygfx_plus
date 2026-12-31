#pragma once
#include "skygfx.h"

// pipeline_shaders.h - role contract: shader loading.
//
// pipeline_shaders.cpp owns the shader-handle globals (declared extern in
// skygfx.h), makePS/makeVS (resource -> RwD3D9 shader) and the one-shot
// CreateShaders() that loads every IDR_* handle. GetCloudsPS / GetTreeAlphaPS
// are thin handle getters for the passes that bind them.
//
// Handles stay global and keep their names: other TUs reach them through
// skygfx.h. A new shader means a handle here, a makePS/makeVS line in
// CreateShaders, and its resource in resources/resource.h - nothing else.
//
// Variant registry consumer: CreateShaders ends with ShaderVariant_Init() (the
// [ShaderVar] receipt) and the first 8 makePS/makeVS binds each emit one
// [ShaderVarBind] name/key line, so a NULL handle can be traced to its variant.
