#pragma once

// chars_render.h - render TU for the chars module.
// Holds the 0x7491C0 hook chain, the RpClumpRender span wrapper install and
// the SSS blur pass. Public entry points stay in chars.h
// (chars_InstallPedContract, chars_drawSSSBlur); cross-TU statics are in
// chars_shared.h. No additional surface.
