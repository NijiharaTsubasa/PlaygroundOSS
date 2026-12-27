#ifndef KLB_FONT_RASTERIZER_H
#define KLB_FONT_RASTERIZER_H

#include "CPFInterface.h"

// IPlatformRequest::getFont returns a texture rasterizer, not a widget font.
struct FontRasterizer {
	virtual void release() = 0;
	virtual void getTextInfo(const char* text, STextInfo* info) = 0;
	// One cumulative 26.6 pen position per Unicode scalar, in input order.
	// Text is UTF-8; count is the expected number of scalars and buffer capacity.
	virtual bool getTextAdvances(const char* text, u32* advances, u32 count) = 0;
	virtual void renderText(s32 x, s32 y, const char* text, u8* buffer, u32 color, u32 w, u32 h, s32 stride, bool packed) = 0;
protected:
	virtual ~FontRasterizer() {}
};

#endif
