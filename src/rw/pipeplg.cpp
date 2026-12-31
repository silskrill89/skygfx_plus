#include "skygfx.h"

// GTA pipeline

RwInt32 &gtaPipeOffset = *(RwInt32*)0x8D6080;

uint32
GetPipelineID(RpAtomic *atomic)
{
	// 0 is the game's "no PS2 pipe ID" value. Guard the object and the game
	// plugin offset: reading through an unattached offset (-1) would read the
	// RpAtomic header instead of the plugin slot.
	if(atomic == NULL || gtaPipeOffset <= 0)
		return 0;
	return *RWPLUGINOFFSET(uint32, atomic, gtaPipeOffset);
}

void
SetPipelineID(RpAtomic *atomic, uint32 id)
{
	if(atomic == NULL || gtaPipeOffset <= 0)
		return;
	*RWPLUGINOFFSET(uint32, atomic, gtaPipeOffset) = id;
}

// PDS pipeline hack

#define PDS_PLUGIN_DATA_SIZE ((RwInt32)sizeof(RwUInt32))

RwInt32 pdsMatOffset;
RwInt32 pdsAtmOffset;

void*
pdsConstruct(void *object, RwInt32 offsetInObject, RwInt32 sizeInObject)
{
	if(object == NULL || offsetInObject <= 0 || sizeInObject < PDS_PLUGIN_DATA_SIZE)
		return object;
	*RWPLUGINOFFSET(RwUInt32, object, offsetInObject) = 0;
	return object;
}

void*
pdsCopy(void *dstObject, const void *srcObject, RwInt32 offsetInObject, RwInt32 sizeInObject)
{
	if(dstObject == NULL || srcObject == NULL || offsetInObject <= 0 ||
	   sizeInObject < PDS_PLUGIN_DATA_SIZE)
		return dstObject;
	*RWPLUGINOFFSET(RwUInt32, dstObject, offsetInObject) = *RWPLUGINOFFSETCONST(RwUInt32, srcObject, offsetInObject);
	return dstObject;
}

RwBool
pdsMatCB(void *object, RwInt32 offsetInObject, RwInt32 sizeInObject, RwUInt32 extraData)
{
	if(object == NULL || offsetInObject <= 0 || sizeInObject < PDS_PLUGIN_DATA_SIZE)
		return FALSE;
	*RWPLUGINOFFSET(RwUInt32, object, offsetInObject) = extraData;
	return TRUE;
}

RwBool
pdsAtmCB(void *object, RwInt32, RwInt32, RwUInt32 extraData)
{
	if(object == NULL)
		return FALSE;
	RpAtomic *atomic = (RpAtomic*)object;
	if(extraData == PDS_PS2_CustomBuilding_AtmPipeID ||
	   extraData == PDS_PS2_CustomBuildingEnvMap_AtmPipeID ||
	   extraData == PDS_PS2_CustomBuildingUVA_AtmPipeID)
		if(CCustomBuildingPipeline__ObjPipeline){
			atomic->pipeline = CCustomBuildingPipeline__ObjPipeline;
			SetPipelineID(atomic, RSPIPE_PC_CustomBuilding_PipeID);
		}
	if(extraData == PDS_PS2_CustomBuildingDN_AtmPipeID ||
	   extraData == PDS_PS2_CustomBuildingDNEnvMap_AtmPipeID ||
	   extraData == PDS_PS2_CustomBuildingDNUVA_AtmPipeID)
		if(CCustomBuildingDNPipeline__ObjPipeline){
			atomic->pipeline = CCustomBuildingDNPipeline__ObjPipeline;
			SetPipelineID(atomic, RSPIPE_PC_CustomBuildingDN_PipeID);
		}
	return TRUE;
}

// Latched once the object plugin has been registered but the stream-rights
// callback could not be installed. RenderWare has no plugin-unregister API, so
// a retry would register plugin ID 0x131 a second time and append another
// registry entry; the failure is permanent for this session.
static bool s_pdsAttachFailed = false;

int
PDSPipePluginAttach(void)
{
	//pdsMatOffset = RpMaterialRegisterPlugin(4, 0x131, pdsConstruct, NULL, pdsCopy);
	if(pdsAtmOffset > 0)
		return 1;	// already attached: do not register the same plugin ID twice
	if(s_pdsAttachFailed)
		return 0;	// partial attach: do not stack another 0x131 registration

	RwInt32 offset = RpAtomicRegisterPlugin(0, 0x131, NULL, NULL, NULL);
	if(offset <= 0){
		dbglog("PDS plugin: RpAtomicRegisterPlugin failed (%d)", offset);
		return 0;
	}
	pdsAtmOffset = offset;
	if(RpAtomicSetStreamRightsCallBack(0x131, pdsAtmCB) < 0){
		// Without the rights callback the PS2 building atomics are never
		// remapped. Mark the plugin inactive; it cannot be unregistered, so
		// latch the failure to keep later attach attempts from re-registering.
		pdsAtmOffset = 0;
		s_pdsAttachFailed = true;
		dbglog("PDS plugin: RpAtomicSetStreamRightsCallBack failed");
		return 0;
	}
	//RpMaterialSetStreamRightsCallBack(0x131, pdsMatCB);
	dbglog("PDS plugin: attached at offset %d", pdsAtmOffset);
	return 1;
}
