#ifndef SKYGFX_STATECONTRACT_H
#define SKYGFX_STATECONTRACT_H

#include "skygfx.h"

enum StateProfile
{
	SP_Opaque,
	SP_Cutout,
	SP_Faded,
	SP_AdditiveGlow,
	SP_ScreenCopy,
	SP_FontHUD,
	SP_MenuWorld,
	SP_RadarAuthored,
	SP_WaterDepth,
	SP_PedSkinOpaque,
	SP_ShadowDecal,
	SP_FullscreenPass,
	SP_Multiply,
	SP_COUNT
};

enum ScState
{
	SC_BlendEnable,
	SC_SrcBlend,
	SC_DestBlend,
	SC_ZWrite,
	SC_ZEnable,
	SC_ZFunc,
	SC_AlphaFunc,
	SC_AlphaRef,
	SC_AlphaTestEnable,
	SC_BlendOp,
	SC_SepAlpha,
	SC_ColorWrite,
	SC_Cull,
	SC_FogEnable,
	SC_COUNT
};

struct StateTxn
{
	DWORD l1[SC_COUNT];
	DWORD l2[SC_COUNT];
	DWORD l3[SC_COUNT];
	bool l1Valid[SC_COUNT];
	bool l2Valid[SC_COUNT];
	bool l3Valid[SC_COUNT];
	StateProfile profile;
	const char *producer;
};

void pipeDeviceStateSet(D3DRENDERSTATETYPE state, DWORD value);
const char *stateProfileName(StateProfile profile);
DWORD stateProfileValue(StateProfile profile, ScState state);
void stateProfileApply(StateProfile profile, const char *producer);
void stateTxnBegin(StateTxn &txn, StateProfile profile, const char *producer);
void stateTxnEnd(StateTxn &txn);
void stateContractSyncDeviceFromCache(const char *producer);
void stateContractSyncCacheFromDevice(const char *producer);
void stateContractReceipt(const char *tag, const char *producer, StateProfile profile, const StateTxn *txn, int applied);

#endif
