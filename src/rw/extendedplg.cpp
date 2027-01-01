#include "skygfx.h"

//#include <fstream>
//extern std::fstream lg;

extern bool forceWindShader;

RwInt32 ededAtmOffset;

// Layout of the atomic plugin slot: one RwUInt32 holding a DefinedVertexShader.
#define EDED_PLUGIN_DATA_SIZE ((RwInt32)sizeof(RwUInt32))

uint8 GetDefinedShader(RpAtomic* atomic)
{
	// ededAtmOffset <= 0 means the plugin is not attached (yet, or registration
	// failed). RWPLUGINOFFSET(..., 0) would read the RpAtomic header, whose first
	// byte is RwObject::type == rpATOMIC == 1 == DefinedVertexShader::WIND, so
	// every atomic would be misread as WIND. Fall back to DEFAULT instead.
	if (atomic == NULL || ededAtmOffset <= 0)
		return (uint8)DefinedVertexShader::DEFAULT;
	return *RWPLUGINOFFSET(uint8, atomic, ededAtmOffset);
}

void SetDefinedShader(RpAtomic* atomic, uint8 shader)
{
	if (atomic == NULL || ededAtmOffset <= 0)
		return;
	if ((unsigned int)shader >= (unsigned int)DefinedVertexShader::NUMSHADERS)
		shader = (uint8)DefinedVertexShader::DEFAULT;
	*RWPLUGINOFFSET(uint8, atomic, ededAtmOffset) = shader;
}

void* ededConstruct(void* object, RwInt32 offsetInObject, RwInt32)
{
	if (object == NULL || offsetInObject <= 0)
		return object;
	// forceWindShader purged (INI slimming): baked OFF (shipped default) —
	// the slot stays DEFAULT, exactly like a live INI with 0.
	*RWPLUGINOFFSET(RwUInt32, object, offsetInObject) = DefinedVertexShader::DEFAULT;
	return object;
}

void* ededCopy(void* dstObject, const void* srcObject, RwInt32 offsetInObject, RwInt32)
{
	if (dstObject == NULL || srcObject == NULL || offsetInObject <= 0)
		return dstObject;
	*RWPLUGINOFFSET(RwUInt32, dstObject, offsetInObject) = *RWPLUGINOFFSETCONST(RwUInt32, srcObject, offsetInObject);
	return dstObject;
}

RwStream* EDEDPluginRead(RwStream* stream, RwInt32 binaryLength, void* object, RwInt32 offsetInObject, RwInt32 sizeInObject)
{
	if (stream == NULL || object == NULL || offsetInObject <= 0 ||
	    sizeInObject < EDED_PLUGIN_DATA_SIZE)
		return NULL;
	// binaryLength comes from the stream chunk header, so it is untrusted: the
	// slot holds exactly one RwUInt32 and a chunk of any other length must not
	// be written into it. Read into a temporary and commit only after checks.
	if (binaryLength != EDED_PLUGIN_DATA_SIZE)
		return NULL;
	RwUInt32 value = (RwUInt32)DefinedVertexShader::DEFAULT;
	if (RwStreamRead(stream, &value, (RwUInt32)sizeof(value)) != (RwUInt32)sizeof(value))
		return NULL;
	if (value >= (RwUInt32)DefinedVertexShader::NUMSHADERS)
		value = (RwUInt32)DefinedVertexShader::DEFAULT;
	*RWPLUGINOFFSET(RwUInt32, object, offsetInObject) = value;
	return stream;
}

RwInt32 EDEDPluginGetSize(const void* object, RwInt32 offsetInObject, RwInt32 sizeInObject)
{
	return EDED_PLUGIN_DATA_SIZE;
}

// RwStreamWrite (GTA SA 1.0 US 0x7ECB30, plugin-sdk RenderWare.cpp:86). The
// plugin previously registered EDEDPluginRead with a NULL write callback while
// EDEDPluginGetSize reports 4 bytes, so streaming an atomic out either skipped
// the slot or called a NULL callback. Write the same 4-byte little-endian
// slot that EDEDPluginRead expects.
static RwStream *(__cdecl *s_RwStreamWrite)(RwStream *stream, const void *buffer, RwUInt32 length) =
	(RwStream *(__cdecl *)(RwStream *, const void *, RwUInt32))0x7ECB30;

RwStream* EDEDPluginWrite(RwStream* stream, RwInt32 binaryLength, const void* object,
                          RwInt32 offsetInObject, RwInt32 sizeInObject)
{
	if (stream == NULL || object == NULL || offsetInObject <= 0 ||
	    sizeInObject < EDED_PLUGIN_DATA_SIZE)
		return NULL;
	if (binaryLength != EDED_PLUGIN_DATA_SIZE)
		return NULL;
	RwUInt32 value = *RWPLUGINOFFSETCONST(RwUInt32, object, offsetInObject);
	if (s_RwStreamWrite(stream, &value, (RwUInt32)sizeof(value)) == NULL)
		return NULL;
	return stream;
}

// Latched once the object plugin was registered but stream registration failed.
// RW cannot unregister a plugin, so retrying would register 0xEDED again and
// stack a duplicate registry entry.
static bool s_ededAttachFailed = false;

int
EDEDPluginAttach(void)
{
	if (ededAtmOffset > 0)
		return 1;	// already attached: do not register the same plugin ID twice
	if (s_ededAttachFailed)
		return 0;	// partial attach: do not stack another 0xEDED registration

	// Publish the offset only after registration succeeded: a failed
	// RpAtomicRegisterPlugin returns <= 0, which must never be used as offset.
	RwInt32 offset = RpAtomicRegisterPlugin(EDED_PLUGIN_DATA_SIZE, 0xEDED, ededConstruct, NULL, ededCopy);
	if (offset <= 0) {
		dbglog("EDED plugin: RpAtomicRegisterPlugin failed (%d)", offset);
		return 0;
	}
	ededAtmOffset = offset;
	if (RpAtomicRegisterPluginStream(0xEDED, EDEDPluginRead, EDEDPluginWrite, EDEDPluginGetSize) < 0) {
		// Cannot stream the slot: mark as not attached so the accessors fall
		// back to DEFAULT; the object plugin itself cannot be unregistered.
		ededAtmOffset = 0;
		s_ededAttachFailed = true;
		dbglog("EDED plugin: RpAtomicRegisterPluginStream failed");
		return 0;
	}
	dbglog("EDED plugin: attached at offset %d", ededAtmOffset);
	return 1;
}
