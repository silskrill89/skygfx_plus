#include "statecontract.h"

extern IDirect3DDevice9 *&d3d9device;

static const D3DRENDERSTATETYPE kScD3D[SC_COUNT] = {
	D3DRS_ALPHABLENDENABLE,
	D3DRS_SRCBLEND,
	D3DRS_DESTBLEND,
	D3DRS_ZWRITEENABLE,
	D3DRS_ZENABLE,
	D3DRS_ZFUNC,
	D3DRS_ALPHAFUNC,
	D3DRS_ALPHAREF,
	D3DRS_ALPHATESTENABLE,
	D3DRS_BLENDOP,
	D3DRS_SEPARATEALPHABLENDENABLE,
	D3DRS_COLORWRITEENABLE,
	D3DRS_CULLMODE,
	D3DRS_FOGENABLE
};

static const RwRenderState kScL1[SC_COUNT] = {
	rwRENDERSTATEVERTEXALPHAENABLE,
	rwRENDERSTATESRCBLEND,
	rwRENDERSTATEDESTBLEND,
	rwRENDERSTATEZWRITEENABLE,
	rwRENDERSTATEZTESTENABLE,
	rwRENDERSTATENARENDERSTATE,
	rwRENDERSTATEALPHATESTFUNCTION,
	rwRENDERSTATEALPHATESTFUNCTIONREF,
	rwRENDERSTATENARENDERSTATE,
	rwRENDERSTATENARENDERSTATE,
	rwRENDERSTATENARENDERSTATE,
	rwRENDERSTATENARENDERSTATE,
	rwRENDERSTATECULLMODE,
	rwRENDERSTATEFOGENABLE
};

static const DWORD kScProfile[SP_COUNT][SC_COUNT] = {
	{
		FALSE, D3DBLEND_ONE, D3DBLEND_ZERO, TRUE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, TRUE
	},
	{
		FALSE, D3DBLEND_ONE, D3DBLEND_ZERO, TRUE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, TRUE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, TRUE
	},
	{
		TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, FALSE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, TRUE
	},
	{
		TRUE, D3DBLEND_ONE, D3DBLEND_ONE, FALSE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, TRUE
	},
	{
		TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, FALSE, FALSE, D3DCMP_ALWAYS,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_NONE, FALSE
	},
	{
		TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, FALSE, FALSE, D3DCMP_ALWAYS,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_NONE, FALSE
	},
	{
		FALSE, D3DBLEND_ONE, D3DBLEND_ZERO, TRUE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, TRUE
	},
	{
		TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, FALSE, FALSE, D3DCMP_ALWAYS,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_NONE, FALSE
	},
	{
		FALSE, D3DBLEND_ONE, D3DBLEND_ZERO, TRUE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_NONE, TRUE
	},
	{
		FALSE, D3DBLEND_ONE, D3DBLEND_ZERO, TRUE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, TRUE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, TRUE
	},
	{
		TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, FALSE, TRUE,
		D3DCMP_LESSEQUAL, D3DCMP_GREATEREQUAL, 0, TRUE, D3DBLENDOP_ADD,
		FALSE, D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, FALSE
	},
	{
		FALSE, D3DBLEND_ONE, D3DBLEND_ZERO, FALSE, FALSE, D3DCMP_ALWAYS,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_NONE, FALSE
	},
	{
		TRUE, D3DBLEND_ZERO, D3DBLEND_SRCCOLOR, TRUE, TRUE, D3DCMP_LESSEQUAL,
		D3DCMP_GREATEREQUAL, 1, FALSE, D3DBLENDOP_ADD, FALSE,
		D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, TRUE
	}
};

static const char *kScProfileName[SP_COUNT] = {
	"Opaque", "Cutout", "Faded", "AdditiveGlow", "ScreenCopy", "FontHUD",
	"MenuWorld", "RadarAuthored", "WaterDepth", "PedSkinOpaque", "ShadowDecal", "FullscreenPass", "Multiply"
};

const char *
stateProfileName(StateProfile profile)
{
	if(profile < 0 || profile >= SP_COUNT)
		return "Invalid";
	return kScProfileName[profile];
}

DWORD
stateProfileValue(StateProfile profile, ScState state)
{
	if(profile < 0 || profile >= SP_COUNT || state < 0 || state >= SC_COUNT)
		return 0;
	return kScProfile[profile][state];
}

void
stateProfileApply(StateProfile profile, const char *producer)
{
	if(profile < 0 || profile >= SP_COUNT)
		return;
	for(int i = 0; i < SC_COUNT; i++)
		pipeDeviceStateSet(kScD3D[i], kScProfile[profile][i]);
	stateContractReceipt("state_apply", producer, profile, NULL, 1);
}

void
stateTxnBegin(StateTxn &txn, StateProfile profile, const char *producer)
{
	memset(&txn, 0, sizeof(txn));
	txn.profile = profile;
	txn.producer = producer;

	IDirect3DDevice9 *dev = d3d9device;
	for(int i = 0; i < SC_COUNT; i++){
		if(kScL1[i] != rwRENDERSTATENARENDERSTATE){
			RwUInt32 v = 0;
			RwRenderStateGet(kScL1[i], &v);
			txn.l1[i] = (DWORD)v;
			txn.l1Valid[i] = true;
		}
		{
			RwUInt32 v = 0;
			RwD3D9GetRenderState((RwUInt32)kScD3D[i], &v);
			txn.l2[i] = (DWORD)v;
			txn.l2Valid[i] = true;
		}
		if(dev){
			DWORD v = 0;
			if(SUCCEEDED(dev->GetRenderState(kScD3D[i], &v))){
				txn.l3[i] = v;
				txn.l3Valid[i] = true;
			}
		}
	}
	stateProfileApply(profile, producer);
}

void
stateTxnEnd(StateTxn &txn)
{
	int restored = 0;
	int diverged = 0;
	IDirect3DDevice9 *dev = d3d9device;
	for(int i = 0; i < SC_COUNT; i++){
		if(!txn.l1Valid[i] && !txn.l2Valid[i] && !txn.l3Valid[i])
			continue;
		if(txn.l1Valid[i] && txn.l2Valid[i] && txn.l1[i] != txn.l2[i])
			diverged++;
		if(txn.l2Valid[i] && txn.l3Valid[i] && txn.l2[i] != txn.l3[i])
			diverged++;
		if(txn.l1Valid[i] && kScL1[i] != rwRENDERSTATENARENDERSTATE)
			RwRenderStateSet(kScL1[i], (void*)txn.l1[i]);
		if(txn.l2Valid[i])
			RwD3D9SetRenderState((RwUInt32)kScD3D[i], txn.l2[i]);
		if(txn.l3Valid[i] && dev)
			dev->SetRenderState(kScD3D[i], txn.l3[i]);
		restored++;
	}
	stateContractReceipt("state_restore", txn.producer, txn.profile, &txn,
		restored);
	(void)diverged;
}

static const DWORD kScFallback[SC_COUNT] = {
	TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, TRUE, D3DZB_TRUE,
	D3DCMP_LESSEQUAL, D3DCMP_GREATEREQUAL, 1, TRUE, D3DBLENDOP_ADD, FALSE,
	D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, TRUE
};

void
stateContractSyncDeviceFromCache(const char *producer)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	int synced = 0;
	for(int i = 0; i < SC_COUNT; i++){
		DWORD v = kScFallback[i];
		RwD3D9GetRenderState((RwUInt32)kScD3D[i], &v);
		dev->SetRenderState(kScD3D[i], v);
		synced++;
	}
	stateContractReceipt("state_sync_dev", producer, SP_COUNT, NULL, synced);
}

void
stateContractSyncCacheFromDevice(const char *producer)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	int synced = 0;
	for(int i = 0; i < SC_COUNT; i++){
		DWORD v = kScFallback[i];
		if(SUCCEEDED(dev->GetRenderState(kScD3D[i], &v))){
			RwD3D9SetRenderState((RwUInt32)kScD3D[i], v);
			synced++;
		}
	}
	stateContractReceipt("state_sync_cache", producer, SP_COUNT, NULL, synced);
}

void
stateContractReceipt(const char *tag, const char *producer, StateProfile profile,
	const StateTxn *txn, int applied)
{
	if(!dbglog_throttle(tag))
		return;
	int div = 0;
	if(txn){
		for(int i = 0; i < SC_COUNT; i++){
			if(txn->l1Valid[i] && txn->l2Valid[i] && txn->l1[i] != txn->l2[i])
				div++;
			else if(txn->l2Valid[i] && txn->l3Valid[i] && txn->l2[i] != txn->l3[i])
				div++;
		}
	}
	dbglog("[%s] producer=%s profile=%s applied=%d divergence=%d",
		tag, producer ? producer : "?", stateProfileName(profile), applied, div);
}
