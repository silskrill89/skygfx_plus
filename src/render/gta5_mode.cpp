// ============================================================
// GTA V dedicated pipeline mode (RAGE-9 lane) - STUB implementation.
//
// Owns nothing but the mode flag today: PIPELINE_GTA5 selection sets
// config->gta5Mode, GTA5_IsActive() is the runtime query, and
// GTA5_Init/Shutdown are the lifecycle seams the RAGE-3/4/5/7 lanes
// will fill with shader/resource ownership. No render state is
// touched here, so this cannot change any existing pipeline's output.
// ============================================================

#include "skygfx.h"
#include "gta5_mode.h"

bool
GTA5_IsActive(void)
{
	return config != NULL && config->gta5Mode != 0;
}

void
GTA5_ApplyPipeline(Config *c)
{
	if(c == NULL)
		return;
	if(c->gta5Mode == 0){
		c->gta5Mode = 1;
		dbglog("[GTA5] pipeline selected: gta5Mode=1 (stub - concrete shader binds land in RAGE-3/4/5/7)");
	}
	c->pipeline = PIPELINE_GTA5;
}

void
GTA5_Init(void)
{
	if(dbglog_first("gta5_init"))
		dbglog("[GTA5] init (stub): active=%d", GTA5_IsActive() ? 1 : 0);
}

void
GTA5_Shutdown(void)
{
	if(dbglog_first("gta5_shutdown"))
		dbglog("[GTA5] shutdown (stub)");
}
