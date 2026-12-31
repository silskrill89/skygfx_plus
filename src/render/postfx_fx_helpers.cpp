// =============================================================================
// postfx_fx_helpers.cpp - post-effect helper functions: half-float decode and
// bloom-mip max-channel readback (FxPostHalfToFloat, FxPostSurfaceMax,
// FxPostBloomMipMax) plus sun-direction screen projection (FxGetSunScreenPos),
// split out of postfx.cpp.
//
// Pure code move out of postfx.cpp - no behaviour change: every moved definition
// is byte-identical to the original. Header moves: FX_PFW_WF_GRID and
// FX_PFW_WF_BINS -> postfx_internal.h. Linkage edits in this step: `static`
// stripped from FxPostSurfaceMax, FxPostBloomMipMax and FxGetSunScreenPos
// (declared in postfx_internal.h); the stale `static float FxPostBloomMipMax
// (void);` prototype in postfx.cpp is dropped (the header declares it).
// FxPostHalfToFloat is now non-static (extern in postfx_luminance.cpp for the
// [LumAudit] FP16 readback); FxPassToRT stays in postfx.cpp.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_internal.h"

// Half-float (D3DFMT_A16B16G16R16F) -> float; NaN returns -1 sentinel, +Inf
// caps at the half max so a garbage mip reports a large finite number.
// Non-static: postfx_luminance.cpp decodes the [LumAudit] FP16 readbacks with
// the same converter (declared extern there; header out of this lane's scope).
float FxPostHalfToFloat(unsigned short h)
{
	unsigned sign = (unsigned)(h >> 15) & 1u;
	unsigned exp  = (unsigned)(h >> 10) & 0x1Fu;
	unsigned mant = (unsigned)h & 0x3FFu;
	if(exp == 0){
		if(mant == 0)
			return sign ? -0.0f : 0.0f;
		float v = (float)mant * (1.0f / 16777216.0f); // mant * 2^-24
		return sign ? -v : v;
	}
	if(exp == 31)
		return mant ? -1.0f : 65504.0f;
	unsigned bits = (sign << 31) | ((exp + 112u) << 23) | (mant << 13);
	float v;
	memcpy(&v, &bits, sizeof(v));
	return v;
}

// Max channel value over a bounded 64x64 grid of one bloom mip surface.
// SEH-guarded, POD-only body; returns false when the readback is unavailable.
bool FxPostSurfaceMax(IDirect3DSurface9 *src, float *outMax)
{
	if(outMax) *outMax = -1.0f;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || !src)
		return false;
	IDirect3DSurface9 *volatile sys = NULL;
	HRESULT hr = E_FAIL;
	float mx = -1.0f;
	bool ok = false;

	__try {
		D3DSURFACE_DESC desc;
		if(FAILED(src->GetDesc(&desc)) || desc.Width < 1 || desc.Height < 1)
			__leave;
		DWORD w = desc.Width, h = desc.Height;
		const bool halfFmt = (desc.Format == D3DFMT_A16B16G16R16F);
		const bool byteFmt = (desc.Format == D3DFMT_A8R8G8B8 || desc.Format == D3DFMT_X8R8G8B8);
		if(!halfFmt && !byteFmt)
			__leave;
		IDirect3DSurface9 *capSys = NULL;
		hr = dev->CreateOffscreenPlainSurface(w, h, desc.Format,
			D3DPOOL_SYSTEMMEM, &capSys, NULL);
		if(FAILED(hr) || !capSys)
			__leave;
		sys = capSys;
		hr = dev->GetRenderTargetData(src, sys);
		if(FAILED(hr))
			__leave;
		D3DLOCKED_RECT lr;
		if(FAILED(sys->LockRect(&lr, NULL, D3DLOCK_READONLY)))
			__leave;
		int nx = (w < FX_PFW_WF_GRID) ? (int)w : FX_PFW_WF_GRID;
		int ny = (h < FX_PFW_WF_GRID) ? (int)h : FX_PFW_WF_GRID;
		float mxv = 0.0f;
		bool any = false;
		for(int gy = 0; gy < ny; gy++){
			int y = (int)((size_t)gy * (h - 1) / (ny > 1 ? ny - 1 : 1));
			const BYTE *row = (const BYTE*)lr.pBits + (size_t)y * lr.Pitch;
			for(int gx = 0; gx < nx; gx++){
				int x = (int)((size_t)gx * (w - 1) / (nx > 1 ? nx - 1 : 1));
				float r, g, b;
				if(halfFmt){
					const unsigned short *p = (const unsigned short*)row + (size_t)x * 4;
					r = FxPostHalfToFloat(p[0]);
					g = FxPostHalfToFloat(p[1]);
					b = FxPostHalfToFloat(p[2]);
				}else{
					b = row[x * 4 + 0] / 255.0f;
					g = row[x * 4 + 1] / 255.0f;
					r = row[x * 4 + 2] / 255.0f;
				}
				// `any` marks a valid finite sample, not a non-zero one: an
				// all-black mip is a valid readback of 0.0, not a failure.
				// Previously every sample==0 left any=false -> ok=false ->
				// outMax=-1, which [WhiteFrame] printed as a readback error.
				if(r >= 0.0f && r < 3.0e38f){ any = true; if(r > mxv) mxv = r; }
				if(g >= 0.0f && g < 3.0e38f){ any = true; if(g > mxv) mxv = g; }
				if(b >= 0.0f && b < 3.0e38f){ any = true; if(b > mxv) mxv = b; }
			}
		}
		sys->UnlockRect();
		if(any){ mx = mxv; ok = true; }
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		hr = E_FAIL;
		ok = false;
	}
	if(sys) sys->Release();
	if(ok && outMax)
		*outMax = mx;
	return ok;
}

// Max channel value across all live bloom mips (max over mip0..mipN-1).
// Called only when a [WhiteFrame] line is actually emitted (throttled), so
// the readback is bounded to white frames; -1 when no bloom RT exists.
float FxPostBloomMipMax(void)
{
	int n = s_fxBloomMips;
	if(n <= 0)
		return -1.0f;
	if(n > FX_MAX_BLOOM_MIPS)
		n = FX_MAX_BLOOM_MIPS;
	float mx = -1.0f;
	for(int i = 0; i < n; i++){
		IDirect3DSurface9 *src = g_fxBloomSurf[i];
		if(!src)
			continue;
		float m = -1.0f;
		if(FxPostSurfaceMax(src, &m) && m > mx)
			mx = m;
	}
	return mx;
}

// Project the sun direction to screen UV - same idiom as DrawGodRays (the
// matrix rows there are the proven convention; kept local so the existing
// pass stays untouched). Returns false when the sun is behind the camera or
// far enough off screen that scattering is invisible.
bool FxGetSunScreenPos(float *outX, float *outY)
{
	if(!outX || !outY)
		return false;
	float sunD[3];
	GetSunDirection(sunD[0], sunD[1], sunD[2]);
	if(!(sunD[0] == sunD[0]) || !(sunD[1] == sunD[1]) || !(sunD[2] == sunD[2])){
		if(dbglog_throttle("sun_gate"))
			dbglog("[SunGate] reject: non-finite sun dir (%.3f,%.3f,%.3f)", sunD[0], sunD[1], sunD[2]);
		return false;
	}
	D3DMATRIX &viewMat = _RwD3D9D3D9ViewTransform;
	D3DMATRIX &projMat = _RwD3D9D3D9ProjTransform;
	float vx = sunD[0] * viewMat.m[0][0] + sunD[1] * viewMat.m[1][0] + sunD[2] * viewMat.m[2][0];
	float vy = sunD[0] * viewMat.m[0][1] + sunD[1] * viewMat.m[1][1] + sunD[2] * viewMat.m[2][1];
	float vz = sunD[0] * viewMat.m[0][2] + sunD[1] * viewMat.m[1][2] + sunD[2] * viewMat.m[2][2];
	float cx = vx * projMat.m[0][0];
	float cy = vy * projMat.m[1][1];
	float cz = vz * projMat.m[2][2];
	// Perspective divide factor for a direction (w=0) in the row-vector D3D
	// projection: w_clip = v * (column 3) = vz * m[2][3] (B23 = 1.0 for a
	// standard perspective proj). Was m[3][2] (B32 = -fn/(f-n), ~-0.1): that
	// mirrored and 1/|B32| (~10x) scaled the UVs and let behind-camera suns
	// pass the gate whenever the sign flipped. B23 == 0 (orthographic proj)
	// has no screen position for a direction at infinity -> reject.
	float cw = vz * projMat.m[2][3];
	if(!(cw > 1e-6f) || !(vz == vz) || !(cz >= 0.0f)){
		if(dbglog_throttle("sun_gate"))
			dbglog("[SunGate] reject: behind/degenerate vz=%.3f cw=%.3f cz=%.3f", vz, cw, cz);
		return false;
	}
	float ndcX = cx / cw;
	float ndcY = cy / cw;
	float sx = ndcX * 0.5f + 0.5f;
	float sy = -ndcY * 0.5f + 0.5f;
	// NaN-safe range test (NaN fails the <= comparison) + documented 0.5-uv
	// soft margin for shafts whose sun is just off-screen.
	if(!(sx >= -0.5f && sx <= 1.5f && sy >= -0.5f && sy <= 1.5f)){
		if(dbglog_throttle("sun_gate"))
			dbglog("[SunGate] reject: offscreen uv=(%.3f,%.3f)", sx, sy);
		return false;
	}
	*outX = sx;
	*outY = sy;
	return true;
}
