/* 
   Copyright 2013 KLab Inc.

   Licensed under the Apache License, Version 2.0 (the "License");
   you may not use this file except in compliance with the License.
   You may obtain a copy of the License at

       http://www.apache.org/licenses/LICENSE-2.0

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
   See the License for the specific language governing permissions and
   limitations under the License.
*/
#include <string>
#include <vector>
#include "CKLBNodeVirtualDocument.h"
#include "FontRasterizer.h"

#include "CKLBTexturePacker.h"
TexturePacker& mgrPacker = TexturePacker::getInstance();

static u32 convertARGB32_RGBA8(u32 argb) {
	u32 dst;
	u8* pDst = (u8*)&dst;
	pDst[0]  = argb>>16;    // R
	pDst[1]  = argb>>8;     // G
	pDst[2]  = argb;        // B
	pDst[3]  = argb>>24;    // A
	return dst;
}

// RGBA8 32 bit encoded
u16 getTo4444(u32 color) {
	u8* pCol = (u8*)&color;

	// Base color.
	u16 col	= 	      ((pCol[2]     ) & 0x00F0)		// Blue
					| ((pCol[1] << 4) & 0x0F00)		// Green
					| ((pCol[0] << 8) & 0xF000)		// Red
					| ((pCol[3] >> 4))				// Alpha
					;
	return col;
}

void RenderContext::setClip	(s32 x0, s32 y0, s32 x1, s32 y1) {
	if (x0 < 0)				{ x0 = 0; }
	if (y0 < 0)				{ y0 = 0; }
	if (x1 > targetWidth)	{ x1 = targetWidth;		}
	if (y1 > targetHeight)	{ y1 = targetHeight;	}

	clipX0 = x0;
	clipY0 = y0;
	clipX1 = x1;
	clipY1 = y1;
}

void RenderContext::setPixelClip(s32 x1, s32 y1, u32 color) {
	if ((x1 < clipX0) || (y1 < clipY0) || (x1 >= clipX1) || (y1 >= clipY1)) {
		return;
	}

	u8* pCol = (u8*)&color;
	if (pCol[3] != 255) {
		int alpha	= pCol[3]; alpha += alpha>>7;		// 0..256
		int nalpha	= 256 - alpha;						// 256..0

		int cb		= alpha * pCol[0];
		int cg		= alpha * pCol[1];
		int cr		= alpha * pCol[2];
		int ca		= alpha * pCol[3];

		u32* pBuf = &pBuffer[x1 + (stride * y1)];
		u8* p8Buf = (u8*)pBuf;

		int b = ((p8Buf[0] * nalpha) + cb)>>8;
		int g = ((p8Buf[1] * nalpha) + cg)>>8;
		int r = ((p8Buf[2] * nalpha) + cr)>>8;
		int ar= ((p8Buf[3] * nalpha) + ca)>>8; // Do NOT use scale (255 vs 256)

		p8Buf	[0] = b;  // B
		p8Buf	[1] = g;  // G
		p8Buf	[2] = r;  // R
		p8Buf	[3] = ar; // A
	} else {
		pBuffer[x1 + (stride * y1)] = color;
	}
}

void RenderContext::setPixelClip4444(s32 x1, s32 y1, u16 color) {
	if ((x1 < clipX0) || (y1 < clipY0) || (x1 >= clipX1) || (y1 >= clipY1)) {
		return;
	}

	int alpha = color >> 12;
	if (alpha != 0xF) {
			alpha  += alpha>>3;							// 0..16
		int nalpha	= 16 - alpha;						// 16..0

		// 4.4 precision
		int cb		= alpha * (color & 0x00F0);
		int cg		= alpha * (color & 0x0F00);
		int cr		= alpha * (color & 0xF000);
		int ca		= alpha * (color & 0x000F);

		u16* pBuf = &((u16*)pBuffer)[x1 + (stride * y1)];
		u16  col = *pBuf;

		int b = (((col & 0x00F0) * nalpha) + cb)>>4;
		int g = (((col & 0x0F00) * nalpha) + cg)>>4;
		int r = (((col & 0xF000) * nalpha) + cr)>>4;
		int ar= (((col & 0x000F) * nalpha) + ca)>>4; // Do NOT use scale (255 vs 256)

		*pBuf++ = (r & 0xF000) | (g & 0x0F00) | (b & 0x00F0) | (ar & 0x000F);
	} else {
		((u16*)pBuffer)[x1 + (stride * y1)] = color;
	}
}

void RenderContext::drawLine(s32 x1, s32 y1, s32 x2, s32 y2, u32 color) {
	x2 -= offsetX;
	x1 -= offsetX;
	y2 -= offsetY;
	y1 -= offsetY;

	s32 d, dx, dy, delta, xincr, x, y;

	dx = x2 - x1; if (dx < 0) { dx = -dx; }
	dy = y2 - y1; if (dy < 0) { dy = -dy; }

	s32 inv = (dx >= dy);
	if (inv) {
		// Swap X and Y
		x = x1; x1 = y1; y1 = x;
		x = x2; x2 = y2; y2 = x;
	}
	
	if (y1 > y2) {
		x = x1; x1 = x2; x2 = x;
		y = y1; y1 = y2; y2 = y;
	}

	xincr = x2 > x1 ? 1 : -1;
	dy = y2 - y1;
	dx = x2 - x1;
	if (dx < 0) { dx = -dx; }
	delta = 2 * dx;
	d = delta - dy;

	x = x1;

	if (format == 4) {
		for (y = y1; y <= y2; ++y) {
			if (inv) {
				setPixelClip(y, x, color);
			} else {
				setPixelClip(x, y, color);
			}
		
			d += delta;
			if (d >= 0) {
				x += xincr;
				d -= (dy<<1);
			}
		}
	} else {
		u16 color16 = getTo4444(color);

		for (y = y1; y <= y2; ++y) {
			if (inv) {
				setPixelClip4444(y, x, color16);
			} else {
				setPixelClip4444(x, y, color16);
			}
		
			d += delta;
			if (d >= 0) {
				x += xincr;
				d -= (dy<<1);
			}
		}
	}
}

void RenderContext::drawRect(s32 x0, s32 y0, s32 x1, s32 y1, u32 color) {
	// Offset done internally.
	drawLine(x0,y0,x1,y0,color);
	drawLine(x1,y0,x1,y1,color);
	drawLine(x1,y1,x0,y1,color);
	drawLine(x0,y1,x0,y0,color);
}

void RenderContext::fillRect(s32 x0, s32 y0, s32 x1, s32 y1, u32 color, bool forceFill) {
	x0 -= offsetX;
	x1 -= offsetX;
	y0 -= offsetY;
	y1 -= offsetY;

	if (x0 < clipX0)	{ x0 = clipX0; }
	if (y0 < clipY0)	{ y0 = clipY0; }
	if (x1 > clipX1)	{ x1 = clipX1; }
	if (y1 > clipY1)	{ y1 = clipY1; }

	if (((color>>24) == 255) || (forceFill)) {
		//
		// OPTIMIZE : use fully ptr, avoid x,y increment, use memcpy32.
		//
		if (format == 4) {
			u32* pBuf = &pBuffer[x0 + (stride * y0)];

			s32 startX0 = x0;
			while (y0 < y1) {
				x0 = startX0;
				while (x0 < x1) {
					*pBuf++ = color;
					x0++;
				}
				pBuf += stride - (x1 - startX0);	// Delta Stride.
				y0++;
			}
		} else {
			u16* pBuf = (u16*)&(((u8*)pBuffer)[x0 + (stride * format * y0)]);

			u16 color16 = getTo4444(color);

			s32 startX0 = x0;
			while (y0 < y1) {
				x0 = startX0;
				while (x0 < x1) {
					*pBuf++ = color16;
					x0++;
				}
				pBuf += stride - (x1 - startX0);	// Delta Stride.
				y0++;
			}
		}
	} else {

		//
		// color is 8 Bit RGBA
		//
		u8* pCol	= (u8*)&color;

		//
		// PreAlpha
		//
		int alpha	= pCol[3]; alpha += alpha>>7;		// 0..256
		int nalpha	= 256 - alpha;						// 256..0

		int cb		= alpha * pCol[0];
		int cg		= alpha * pCol[1];
		int cr		= alpha * pCol[2];
		int ca		= alpha * pCol[3];

		//
		// Dst is also RGBA
		//
		if (format == 4) {
			u32* pBuf = &pBuffer[x0 + (stride * y0)];

			s32 startX0 = x0;
			while (y0 < y1) {
				x0 = startX0;
				while (x0 < x1) {
					u8* p8Buf = (u8*)pBuf;

					int b = ((p8Buf[0] * nalpha) + cb)>>8;
					int g = ((p8Buf[1] * nalpha) + cg)>>8;
					int r = ((p8Buf[2] * nalpha) + cr)>>8;
					int ar= ((p8Buf[3] * nalpha) + ca)>>8; // Do NOT use scale (255 vs 256)

					p8Buf	[0] = b;  // B
					p8Buf	[1] = g;  // G
					p8Buf	[2] = r;  // R
					p8Buf	[3] = ar; // A

					pBuf++;
					x0++;
				}
				pBuf += stride - (x1 - startX0);	// Delta Stride.
				y0++;
			}
		} else {
			u16* pBuf = (u16*)&(((u8*)pBuffer)[x0 + (stride * format * y0)]);

			// 8.8 -> 4.8 precision, then at correct place for addition
			cb >>= 4; cb <<= 4;
			cg >>= 4; cg <<= 8;
			cr >>= 4; cr <<= 12;
			ca >>= 4; // ca <<= 0;

			s32 startX0 = x0;
			while (y0 < y1) {
				x0 = startX0;
				while (x0 < x1) {
					u16  col = *pBuf;

					int b = (((col & 0x00F0) * nalpha) + cb)>>8;
					int g = (((col & 0x0F00) * nalpha) + cg)>>8;
					int r = (((col & 0xF000) * nalpha) + cr)>>8;
					int ar= (((col & 0x000F) * nalpha) + ca)>>8; // Do NOT use scale (255 vs 256)

					*pBuf++ = (r & 0xF000) | (g & 0x0F00) | (b & 0x00F0) | (ar & 0x000F);
					x0++;
				}
				pBuf += stride - (x1 - startX0);	// Delta Stride in pixel
				y0++;
			}
		}
	}
}

#include "CKLBTextTempBuffer.h"

// #define INTERNAL_FILL_WITH_COLOR_TEXPACKER
#ifdef INTERNAL_FILL_WITH_COLOR_TEXPACKER

static u32 colorcount = 0;
u32 getTestColor() {
	colorcount = (colorcount+1) & 0xF;

	u32 colorFill = 0x80FFFFFF;

	switch (colorcount) {
	case 0:	colorFill = 0xFF00FF00; // Green
		break;
	case 1:	colorFill = 0xFFFF0000; // Red
		break;
	case 2:	colorFill = 0xFF0000FF; // Blue
		break;
	case 3:	colorFill = 0xFFFF00FF; // Magenta
		break;
	case 4:	colorFill = 0xFF00FFFF; // Yellow
		break;
	case 5:	colorFill = 0xFFFFFF00; // Cyan
		break;

	case 6:	colorFill = 0xFF80FF80;
		break;
	case 7:	colorFill = 0xFFFF8080;
		break;
	case 8:	colorFill = 0xFF8080FF;
		break;
	case 9:	colorFill = 0xFFFF80FF;
		break;
	case 10:colorFill = 0xFF80FFFF;
		break;
	case 11:colorFill = 0xFFFFFF80;
		break;

	case 12:colorFill = 0xFF80FF00;
		break;
	case 13:colorFill = 0xFFFF8000;
		break;
	case 14:colorFill = 0xFF0080FF;
		break;
	case 15:colorFill = 0xFFFF0080;
		break;
	}

	return colorFill;
}
#endif

void RenderContext::drawImage(s32 x , s32 y , SDrawCommand* pCommand  , u8 alpha) {
	CKLBImageAsset* pImg = (CKLBImageAsset*)pCommand->ptr;

	x -= offsetX;
	y -= offsetY;

	// Screen Space size
	s32 sdx = pCommand->x1 - pCommand->x0;
	s32 sdy = pCommand->y1 - pCommand->y0;
	// Screen Image Corner
	s32 x0 = x;
	s32 y0 = y;
	s32 x1 = x+sdx;
	s32 y1 = y+sdy;
	// Texture Space Top Left
	s32 texX	= pCommand->sx0;
	s32 texY	= pCommand->sy0;

	// Completly outside : skip
	if ((pImg == NULL) || (x1 <= clipX0) || (y1 <= clipY0) || (x0 >= clipX1) || (y0 >= clipY1)) {
		return;
	}

	// Fully inside or partially clipped.
	s32 delta;

	//
	// Top Left Corner Test
	//

	delta = x0 - clipX0;
	// Shorten width  ?
	if (delta < 0)	{	sdx += delta;
						// Left corner in texture space
						if (pCommand->swap) { texY -= delta; } else { texX -= delta; }
						x0 = clipX0;
					}
	// Shorten height ?
	delta = y0 - clipY0;
	if (delta < 0)	{	sdy += delta;	x0 = clipX0;	
						// Left corner in texture space
						if (pCommand->swap) { texX -= delta; } else { texY -= delta; }
					}

	//
	// Bottom Right Corner Test
	//

	delta = clipX1 - x1;
	// Shorten width  ?
	if (delta < 0) { sdx += delta; }
	// Shorten height ?
	delta = clipY1 - y1;
	if (delta < 0) { sdy += delta; }

	u8* pix		= pImg->m_pTextureAsset->m_softTexture;
	s32 lstride	= pImg->m_pTextureAsset->m_width;

	pix = &pix[(texX + (texY * lstride)) * 4];

	lstride *= 4;

	//
	// === Draw ===
	//
	u8* pBuf = (u8*)&pBuffer[x0 + (stride * y0)];

	s32 jmpStrideBuf = (stride - sdx) * 4;
	s32 jmpStrideHoriz;
	s32 jmpStrideVert;

	if (pCommand->swap) {
		jmpStrideHoriz	= lstride;
		jmpStrideVert	= (lstride * (-sdx)) + 4; // Roll back Y pixel in texture space, advance +1 pixel
	} else {
		jmpStrideHoriz	= 4;
		jmpStrideVert	= lstride - (sdx * 4);
	}

	int galpha		= alpha + (alpha>>7);		// 0..256
	// int gnalpha		= 256 - galpha;				// 256..0

	if (format == 4) {
		for (int y=0; y < sdy; y++) {
			for (int x=0; x < sdx; x++) {
				// 0..255 Alpha
				int ca		= (galpha * pix[3] >> 8);	// Pixel Alpha * Global Alpha
				int alpha	= ca + (ca >> 7);
				int nAlpha  = 256 - alpha;

				pBuf[0] = ((pBuf[0] * nAlpha) + (alpha * pix[0])) >> 8; // R
				pBuf[1] = ((pBuf[1] * nAlpha) + (alpha * pix[1])) >> 8; // G
				pBuf[2] = ((pBuf[2] * nAlpha) + (alpha * pix[2])) >> 8; // B
				pBuf[3] = ((pBuf[3] * nAlpha) + (alpha * pix[3])) >> 8; // A

				pBuf+=4;
				pix += jmpStrideHoriz;
			}
			pBuf += jmpStrideBuf;
			pix  += jmpStrideVert;
		}
	} else {
		klb_assertAlways("IMAGE RENDER NOT SUPPORTED in 4444 for virtual doc");
	}
}

#ifdef DEBUG_TEXTURE_PACKER

struct VirtualDocElement {
	static VirtualDocElement* getDocElement(CKLBNodeVirtualDocument* pDoc);
	VirtualDocElement*			pNext;
	CKLBNodeVirtualDocument*	pDoc;
};

VirtualDocElement*	gDocumentList = NULL;
CKLBNodeVirtualDocument*	pIgnore	= NULL;

void setIgnoreVirtualDoc(CKLBNodeVirtualDocument* pDoc) {
	pIgnore = pDoc;	
}

VirtualDocElement* VirtualDocElement::getDocElement(CKLBNodeVirtualDocument* pDoc) {
	VirtualDocElement* pElem = new VirtualDocElement();
	pElem->pDoc = pDoc;
	pElem->pNext= NULL;
	return pElem;
}

void registerVirtualDoc(CKLBNodeVirtualDocument* pDoc) {
	VirtualDocElement* pNewElem = VirtualDocElement::getDocElement(pDoc);
	if (pNewElem) {
		pNewElem->pNext	= gDocumentList;
		gDocumentList	= pNewElem;
	} else {
		klb_assertAlways("allo failure");
	}
}

void unregisterVirtualDoc(CKLBNodeVirtualDocument* pDoc) {
	VirtualDocElement* pElem = gDocumentList;
	VirtualDocElement* pPrev = NULL;

	while (pElem) {
		if (pElem->pDoc == pDoc) {
			break;
		}
		pPrev = pElem;
		pElem = pElem->pNext;
	}

	if (pElem) {
		if (pPrev == NULL) {
			gDocumentList = pElem->pNext;
		} else {
			pPrev->pNext  = pElem->pNext;
		}
		delete pElem;
	} else {
		klb_assertAlways("Item not found : already removed from list");
	}
}

void checkVirtualDocState() {
	VirtualDocElement* pElem = gDocumentList;
	while (pElem) {
		if (pElem->pDoc != pIgnore) {
			pElem->pDoc->check();
		}
		pElem = pElem->pNext;
	}
}

void dumpVirtualDocState(void* pDoc) {
	printf("=== Dump Virtual Doc List ===\n");
	VirtualDocElement* pElem = gDocumentList;
	while (pElem) {
		if (pElem->pDoc == pDoc) {
			printf("Obj : %8X FOUND !!! \n", pElem->pDoc);
		} else {
			printf("Obj : %8X\n", pElem->pDoc);
		}
		pElem = pElem->pNext;
	}
	printf("=== End Dump ===\n");
}

#endif

// Document-local font ownership, text runs and raster operations.
// Commands outlive their font slots. Keep the original request for fitted lines,
// but leave all handle creation, measurement and rendering to the platform.
struct VDocFont {
	int refs;
	u16 size;
	std::string name;
	bool hasName;
	SFontOptions options;
	void* handle;

	VDocFont(u16 pixels, const char* face, bool native, int option, float scale = 1.0f)
	: refs(1), size(pixels), name(face ? face : ""), hasName(face != NULL) {
		options.scale = scale;
		options.useNative = native;
		options.nativeOption = option;
		handle = CPFInterface::getInstance().platform().getFont(size, face, NULL, &options);
	}
	~VDocFont() {
		if (handle) CPFInterface::getInstance().platform().deleteFont(handle);
	}
	void release() {
		if (--refs == 0) { VDocFont* self = this; KLBDELETE(self); }
	}
};

// Text mask filtering and shadow composition.
// Separable box filter on an A8 mask. Radius is in 26.6 pixels; the
// two fractional end samples share one rounding step. Outside is clear.
static void blurTextMask(const u8* src, u8* dst, int count, int lines, int step, int pitch, int radius64)
{
	const int radius = radius64 >> 6;
	const int fraction = radius64 & 63;
	const int scale = 0x800000 / (64 + 2 * radius64);
	for (int line = 0; line < lines; ++line) {
		int sum = 0;
		for (int i = 0; i <= radius && i < count; ++i) sum += src[i * step];
		for (int i = 0; i < count; ++i) {
			const int left = i - radius - 1;
			const int right = i + radius + 1;
			const int a = left >= 0 ? src[left * step] : 0;
			const int b = right < count ? src[right * step] : 0;
			dst[i * step] = (u8)(((sum + (((a + b) * fraction) >> 6)) * scale) >> 17);
			if (i >= radius) sum -= src[(i - radius) * step];
			sum += b;
		}
		if (line + 1 < lines) {
			src += pitch;
			dst += pitch;
		}
	}
}

static void applyTextFX(RenderContext& ctx, int x, int y, const char* text, void* font,
						u32 color, u32 effectColor, int dx, int dy, int blur64, int passes)
{
	if (!font || !text || !*text || !ctx.pBuffer || (ctx.format != 4 && ctx.format != 2)) return;
	STextInfo info = {};
	IPlatformRequest& platform = CPFInterface::getInstance().platform();
	if (!platform.getTextInfo(text, font, &info)) return;
	const int textW = (int)info.width;
	const int ascent = (int)info.ascent;
	const int textH = ascent - (int)info.descent;
	if (textW <= 0 || textH <= 0) return;

	passes = passes > 1 ? 2 : 1;
	int radius64 = blur64 / passes;
	if ((u32)radius64 > 256) radius64 = 256;
	const int pad = (radius64 + 63) >> 6;
	// The input origin includes the space reserved for the shadow.
	x += dx < pad ? pad - dx : 0;
	y += (dy < pad ? pad - dy : 0) - ascent;
	const int left = x < ctx.clipX0 ? ctx.clipX0 : x;
	const int top = y < ctx.clipY0 ? ctx.clipY0 : y;
	const int right = x + textW > ctx.clipX1 ? ctx.clipX1 : x + textW;
	const int bottom = y + textH > ctx.clipY1 ? ctx.clipY1 : y + textH;
	const int sx = x + dx - pad, sy = y + dy - pad;
	const int sl = sx < ctx.clipX0 ? ctx.clipX0 : sx;
	const int st = sy < ctx.clipY0 ? ctx.clipY0 : sy;
	const int sr = sx + textW + pad > ctx.clipX1 ? ctx.clipX1 : sx + textW + pad;
	const int sb = sy + textH + pad > ctx.clipY1 ? ctx.clipY1 : sy + textH + pad;
	if ((left >= right || top >= bottom) && (sl >= sr || st >= sb)) return;

	// Keep source samples outside the visible tile for shadows crossing a seam.
	const int halo = pad * passes;
	const int x0 = (left < sl - dx ? left : sl - dx) - halo;
	const int y0 = (top < st - dy ? top : st - dy) - halo;
	const int w = (right > sr - dx ? right : sr - dx) + halo - x0;
	const int h = (bottom > sb - dy ? bottom : sb - dy) + halo - y0;
	// renderText has a signed 16-bit byte stride and signed baseline coordinates.
	if (w <= 0 || w > 8191 || h <= 0 || h > 65535 || x - x0 < -32768 || y + ascent - y0 > 32767) return;
	const int pixels = w * h;
	u32* buffer = KLBNEWA(u32, pixels);
	if (!buffer) return;
	u8* mask = (u8*)buffer;
	memset(mask, 0, pixels * sizeof(u32));
	if (!platform.renderText(text, font, 0xffffffff, w, h, mask, w * 4, x - x0, y + ascent - y0, false)) {
		KLBDELETEA(buffer);
		return;
	}
	// Compact RGBA in place, leaving room for two scratch planes.
	for (int i = 0; i < pixels; ++i) mask[i] = mask[i * 4 + 3];
	u8* shadow = mask;
	if (radius64) {
		u8* tmp = mask + pixels;
		for (int pass = 0; pass < passes; ++pass) {
			blurTextMask(shadow, tmp, w, h, 1, w, radius64);
			shadow = tmp + pixels;
			blurTextMask(tmp, shadow, h, w, w, 1, radius64);
		}
	}

	const int xEnd = right > sr ? right : sr;
	const int yEnd = bottom > sb ? bottom : sb;
	for (int j = top < st ? top : st; j < yEnd; ++j) {
		for (int i = left < sl ? left : sl; i < xEnd; ++i) {
			const int t = i >= left && i < right && j >= top && j < bottom ? mask[(j - y0) * w + i - x0] : 0;
			const int s = i >= sl && i < sr && j >= st && j < sb ? shadow[(j - dy - y0) * w + i - dx - x0] : 0;
			if (!(t | s)) continue;
			// Coverage supplies alpha. The dominant mask gets the remaining RGB
			// weight, keeping antialiased edges in straight (not premultiplied) RGBA.
			const int behind = ((256 - t) * s) >> 8;
			const int alpha = t + behind;
			const int wt = t > s ? 255 - behind : t;
			const int ws = 255 - wt;
			const int r = (((color >> 16) & 255) * wt + ((effectColor >> 16) & 255) * ws) >> 8;
			const int g = (((color >> 8) & 255) * wt + ((effectColor >> 8) & 255) * ws) >> 8;
			const int b = ((color & 255) * wt + (effectColor & 255) * ws) >> 8;
			const int pos = j * ctx.stride + i;
			if (ctx.format == 4) {
				u8* dst = (u8*)&ctx.pBuffer[pos];
				dst[0] = (u8)r;
				dst[1] = (u8)g;
				dst[2] = (u8)b;
				dst[3] = (u8)alpha;
			} else {
				((u16*)ctx.pBuffer)[pos] = (u16)(((r >> 4) << 12) | ((g >> 4) << 8) | (b & 0xf0) | (alpha >> 4));
			}
		}
	}
	KLBDELETEA(buffer);
}

namespace {
struct WeightRun { size_t start; int code; };
struct ParsedLine {
	std::string text;
	std::vector<WeightRun> runs;
	void change(int code) {
		WeightRun run = {text.size(), code};
		if (!runs.empty() && runs.back().start == run.start) runs.back() = run;
		else runs.push_back(run);
	}
};

static int weightCode(const char* p) {
	if (*p != '{' || p[1] != 'b' || !p[2] || p[3] != '}') return -1;
	const char c = p[2];
	if (c >= '0' && c <= '9') return (c - '0') * 255 / 9;
	if (c >= 'X' && c <= 'Z') return 0x8000 | (c - 'X' + 1);
	if (c >= 'x' && c <= 'z') return 0x8000 | ((c - 'x' + 1) * 17);
	return -1;
}

// Offsets are UTF-8 byte positions. Unknown and incomplete escapes stay literal.
struct ParsedText {
	std::vector<ParsedLine> lines;
	int extra;
	explicit ParsedText(const char* p) : lines(1), extra(0) {
		int code = 0;
		while (p && *p) {
			const int value = weightCode(p);
			if (value >= 0) {
				if (p[2] >= 'x') extra = 1;
				lines.back().change(code = value);
				p += 4;
				continue;
			}
			// Splitting CRLF on LF can leave a CR before the label's padding.
			// Keep the padding, but don't count a phantom line for alignment.
			if (*p == '\r') {
				const char* next = p + 1;
				while (*next == ' ' || *next == '\t') ++next;
				if (!*next) { ++p; continue; }
			}
			if (*p == '\r' || *p == '\n' || (*p == '\\' && p[1] == 'n')) {
				p += (*p == '\\' || (*p == '\r' && p[1] == '\n')) ? 2 : 1;
				lines.push_back(ParsedLine());
				code &= 255;
				if (code) lines.back().change(code);
			} else {
				if (*p == '\\' && p[1] == '\\') ++p;
				lines.back().text += *p++;
			}
		}
	}
};

// Filter only alpha, taking a fresh snapshot for each axis. Transparent RGB
// belongs to the backing layer (not necessarily the foreground glyph color).
void applyTextWeight(RenderContext& ctx, int x, int y, int right, int bottom, int code) {
	x -= ctx.offsetX; y -= ctx.offsetY; right -= ctx.offsetX; bottom -= ctx.offsetY;
	if (x < ctx.clipX0) x = ctx.clipX0;
	if (y < ctx.clipY0) y = ctx.clipY0;
	if (right > ctx.clipX1) right = ctx.clipX1;
	if (bottom > ctx.clipY1) bottom = ctx.clipY1;
	if (x >= right || y >= bottom) return;
	const bool expand = (code & 0x8000) != 0;
	const int radius = (code & 0x30) ? 2 : 1;
	std::vector<u8> row;
	for (int axis = 2; axis; --axis) {
		if (expand ? !(code & axis) : axis != 1) continue;
		const int length = axis == 2 ? bottom - y : right - x;
		const int count = axis == 2 ? right - x : bottom - y;
		const int step = axis == 2 ? ctx.stride : 1;
		row.resize(length);
		for (int j = 0; j < count; ++j) {
			int start = y * ctx.stride + x + j * (axis == 2 ? 1 : ctx.stride);
			for (int i = 0, k = start; i < length; ++i, k += step)
				row[i] = ctx.format == 4 ? ((u8*)ctx.pBuffer)[4*k+3] : (((u16*)ctx.pBuffer)[k] & 15)*17;
			for (int i = 0, k = start; i < length; ++i, k += step) {
				int a = row[i];
				if (expand) {
					for (int n = i-radius; n <= i+radius; ++n)
						if (n >= 0 && n < length && row[n] > a) a = row[n];
				} else {
					int sides = (i ? row[i-1] : 0) + (i+1 < length ? row[i+1] : 0);
					a += (sides * code) >> 9;
					if (a > 255) a = 255;
				}
				if (ctx.format == 4) ((u8*)ctx.pBuffer)[4*k+3] = (u8)a;
				else { u16& v = ((u16*)ctx.pBuffer)[k]; v = (v & 0xfff0) | (a >> 4); }
			}
		}
	}
}

struct VDocLine {
	VDocFont* font;
	std::string text;
	int ascent, dx, dy, blur64, passes;
	u32 shadow;
	VDocLine(VDocFont* f, const std::string& str) : font(f), text(str) { ++font->refs; }
	~VDocLine() { font->release(); }
	void render(RenderContext& ctx, int x, int y, u32 color) {
		x -= ctx.offsetX; y += ascent - ctx.offsetY;
		if (dx || blur64) applyTextFX(ctx, x, y, text.c_str(), font->handle, color, shadow, dx, dy, blur64, passes);
		else CPFInterface::getInstance().platform().renderText(text.c_str(), font->handle, color, ctx.targetWidth, ctx.targetHeight, (u8*)ctx.pBuffer,
			ctx.stride * ctx.format, x, y, ctx.format != 4);
	}
};
}

CKLBNodeVirtualDocument::CKLBNodeVirtualDocument()
:m_commandArray		(NULL)
,m_commandMaxCount	(0)
,m_CurrentCommand	(0)
,m_isVertical		(false)
,m_bgColor			(0x00000000)
,m_viewPortHeight	(0)
,m_viewPortWidth	(0)
,m_currTile			(0)
,m_prevTile			(0x7FFF)
,m_scroll			(0)
,m_prevScroll		(1)
,m_bDisplay			(true)
,m_tileXStart		(0)
,m_tileYStart		(0)
,m_tileXEnd			(0)
,m_tileYEnd			(0)
,m_documentWidth	(0)
,m_documentHeight	(0)
,m_posX				(0)
,m_posY				(0)
,m_bScroll			(false)
//,m_surfA			(NULL_IDX)
//,m_surfB			(NULL_IDX)
,m_bHasChanged		(false)
{
	m_fit = 0;
	m_marqueeOffset = 0;
	m_contentWidth = 0;
	m_nativeFont = false;
	m_fontOption = 3;
	m_deleteRender = false; // Force own management of sprite on destruction.
	for(int i = 0; i < 2; i++) {
		m_drawarea[i].tile = NULL;
		m_drawarea[i].softwareBufTile = NULL;
		m_drawarea[i].surf_handle = NULL_IDX;
	}
	/*
	m_softwareBufferTile[0] = NULL;
	m_softwareBufferTile[1] = NULL;
	m_tile				[0] = NULL;
	m_tile				[1] = NULL;
	*/
	for (int n = 0; n < 5; n++) {
		font[n] = NULL;
	}

	m_format = TexturePacker::getCurrentModeTexture();
#ifdef DEBUG_TEXTURE_PACKER
	registerVirtualDoc(this);
#endif
}

CKLBNodeVirtualDocument::~CKLBNodeVirtualDocument() {
	clearRessources(true, true);
	freeDocument();
#ifdef DEBUG_TEXTURE_PACKER
	unregisterVirtualDoc(this);
	mgrPacker.scan(this);
#endif
}

void CKLBNodeVirtualDocument::clearRessources(bool freeSurface, bool freeFonts) {
	if (freeSurface) {
#ifdef DEBUG_TEXTURE_PACKER
		mgrPacker.setCurrentDelete(this);
#endif
		for(int i = 0; i < 2; i++) {
			if(m_drawarea[i].surf_handle != NULL_IDX) {
				mgrPacker.releaseSurface(m_drawarea[i].surf_handle);
			}
			m_drawarea[i].surf_handle = NULL_IDX;
			m_drawarea[i].softwareBufTile = NULL;
		}
		/*
		if (m_surfA != NULL_IDX) {
			mgrPacker.releaseSurface(m_surfA);
		}

		if (m_surfB != NULL_IDX) {
			mgrPacker.releaseSurface(m_surfB);
		}
#ifdef DEBUG_TEXTURE_PACKER
		mgrPacker.setCurrentDelete(NULL);
#endif

		m_surfA = NULL_IDX;
		m_surfB = NULL_IDX;

		m_softwareBufferTile[0] = NULL;
		m_softwareBufferTile[1] = NULL;
		*/
	}

	CKLBRenderingManager& pRdrMgr = CKLBRenderingManager::getInstance();

	if(m_drawarea[0].tile) {
		setRender(NULL, 0);
		pRdrMgr.releaseCommand(m_drawarea[0].tile);
		if(m_drawarea[1].tile != m_drawarea[0].tile) {
			setRender(NULL,1);
			pRdrMgr.releaseCommand(m_drawarea[1].tile);
		}
	}
	m_drawarea[0].tile = NULL;
	m_drawarea[1].tile = NULL;
/*
	if (m_tile[0]) {
		this->setRender(NULL,0);
		pRdrMgr.releaseCommand(m_tile[0]);
	}

	if (m_tile[1] && m_tile[0] && (m_tile[1] != m_tile[0])) {
		this->setRender(NULL,1);
		pRdrMgr.releaseCommand(m_tile[1]);
	}

	m_tile[1] = NULL;
	m_tile[0] = NULL;
*/
	if(freeFonts) {
		freeFont();
	}
}

void CKLBNodeVirtualDocument::check() {
	klb_assert(m_drawarea[0].softwareBufTile, "VIRTUAL DOC NOT FREED BUT SET TO NULL");
	klb_assert(m_drawarea[0].tile,            "VIRTUAL DOC NOT FREED BUT SET TO NULL");

/*
	if (m_softwareBufferTile[0] == 0) {
		klb_assertAlways("VIRTUAL DOC NOT FREED BUT SET TO NULL");
	}
	if (m_tile[0]==0) {
		klb_assertAlways("VIRTUAL DOC NOT FREED BUT SET TO NULL");
	}
*/
}

void CKLBNodeVirtualDocument::docTextureCompaction(void* ctx, u16 oldsurface, u16 newSurface) {
	CKLBNodeVirtualDocument* pObj = (CKLBNodeVirtualDocument*)ctx;

	// klb_assert((_CrtCheckMemory() != 0), "Heap Error !");
	for(int i = 0; i < 2; i++) {
		if(pObj->m_drawarea[i].surf_handle == oldsurface) {
			VDOCDRAW * pDraw = &(pObj->m_drawarea[i]);
			pDraw->surf_handle = newSurface;

			float u0;
			float v0;
			float u1;
			float v1;
			float stepU;
			float stepV;
			u32*  swBuff;
			mgrPacker.getSurfaceInfo(newSurface, swBuff, u0,v0,u1,v1,stepU,stepV);

			klb_assert(swBuff == pDraw->softwareBufTile, "Consistency of the buffer cannot be taken. ");

			pDraw->leftU	= u0;
			pDraw->upV		= v0;
			pDraw->rightU	= u1;
			pDraw->bottomV	= v1;
			pDraw->stepU	= stepU;
			pDraw->stepV	= stepV;

			pDraw->tile->m_pTexture = mgrPacker.getTextureUsage(newSurface);

			pObj->updateDynSprites(i);

			pObj->markUpMatrix();

			break;
		}
	}
/*
	if (oldsurface == pObj->m_surfA) {
		// Update Object.
		pObj->m_surfA = newSurface;
	} else
	if (oldsurface == pObj->m_surfB) {
		pObj->m_surfB = newSurface;
	}

	// Get UV info
	float u0;
	float v0;
	float u1;
	float v1;
	float stepU;
	float stepV;
	u32*  swBuff;

	mgrPacker.getSurfaceInfo(newSurface, swBuff, u0,v0,u1,v1,stepU,stepV);

	int idx;
	if (pObj->m_softwareBufferTile[0] == swBuff) {
		idx = 0;
	} else if (pObj->m_softwareBufferTile[1] == swBuff) {
		idx = 1;
	} else {
		idx = 0;
		klb_assertAlways("Error");
	}

	// pObj->m_softwareBufferTile[idx] = swBuff; <-- Buffer not reallocated
	pObj->leftU		[idx] = u0;
	pObj->upV		[idx] = v0;
	pObj->rightU	[idx] = u1;
	pObj->bottomV	[idx] = v1;
	pObj->stepU		[idx] = stepU;
	pObj->stepV		[idx] = stepV;

	// Update Vertex
	pObj->m_tile[idx]->m_pTexture = mgrPacker.getTextureUsage(newSurface);
	pObj->updateDynSprites(idx);
	pObj->markUpMatrix();
	*/
	
}

bool CKLBNodeVirtualDocument::setViewPortSize(u32 width, u32 height, float alignOffsetX, float alignOffsetY, u32 priority, bool doScroll) {
	/* TODO : This optimization was buggy, rolled back to old code, but should be looked at.
	if (!((width > m_viewPortWidth) || (height > m_viewPortHeight))) { 
		return true;
	}*/

	bool success = true;
	clearRessources(false,false);
#ifdef DEBUG_TEXTURE_PACKER
	setIgnoreVirtualDoc(this);
#endif

	m_viewPortHeight	= height;
	m_viewPortWidth		= width;
	if ((width == 0) || (height == 0)) {
		//m_bDisplay = true;
		return false;
	}

	m_alignOffsetX = alignOffsetX;
	m_alignOffsetY = alignOffsetY;

	//
	// Allocate Dynamic sprite.
	//
	CKLBRenderingManager& pRdrMgr = CKLBRenderingManager::getInstance();
	CKLBDynSprite* pSprA = pRdrMgr.allocateCommandDynSprite(2*3,2*3);
	CKLBDynSprite* pSprB = doScroll ? pRdrMgr.allocateCommandDynSprite(2*3,2*3) : pSprA;

	if (pSprA && pSprB) {
		m_drawarea[0].tile = pSprA;
		m_drawarea[1].tile = pSprB;
		if (this->setRenderSlotCount(2)) {
			this->setRender(pSprA,0);
			pSprA->changeOrder(pRdrMgr, priority);
			if (doScroll) {
				this->setRender(pSprB,1);
				pSprB->changeOrder(pRdrMgr, priority);
			}
		} else {
			success = false;
		}
	} else {
		success = false;
		if (pSprA) {	pRdrMgr.releaseCommand(pSprA);	}
		if (pSprB) {	pRdrMgr.releaseCommand(pSprB);	}
	}

	u32 texW = width;
	u32 texH = height;
	
	mgrPacker.setFormat(m_format);

	if (m_drawarea[0].surf_handle == NULL_IDX) {
		m_drawarea[0].surf_handle = mgrPacker.allocateSurface(pSprA, texW, texH, this, docTextureCompaction);
		/* Special render state associated to text, not needed now.
		if (m_format == VDFORMAT_8) {
			pSprA->setRenderState(pRdrMgr->getTextState());
		} */
	} else {
		m_drawarea[0].surf_handle = mgrPacker.reallocateSurface(m_drawarea[0].surf_handle, texW, texH);
	}

	if (m_drawarea[0].surf_handle != NULL_IDX) {
		// Success.
		mgrPacker.getSurfaceInfo(m_drawarea[0].surf_handle,
								 m_drawarea[0].softwareBufTile,
								 m_drawarea[0].leftU,
								 m_drawarea[0].upV,
								 m_drawarea[0].rightU,
								 m_drawarea[0].bottomV,
								 m_drawarea[0].stepU,
								 m_drawarea[0].stepV);
		m_drawarea[0].format = m_format;
	}

	m_bScroll = doScroll;

	if (doScroll) {
		if (m_drawarea[1].surf_handle == NULL_IDX) {
			m_drawarea[1].surf_handle = mgrPacker.allocateSurface(pSprB, texW, texH, this, docTextureCompaction);
			/* Special render state associated to text, not needed now.
			if (m_format == VDFORMAT_8) {
				 pSprB->setRenderState(pRdrMgr->getTextState());
			} */
		} else {
			m_drawarea[1].surf_handle = mgrPacker.reallocateSurface(m_drawarea[1].surf_handle, texW, texH);
		}
		m_drawarea[1].format = m_format;

		if (width < height) {
			texW *= 2;
		} else {
			texH *= 2;
		}

		if (m_drawarea[1].surf_handle == NULL_IDX) {
			success = false;
		}
	} else {
		m_drawarea[1].surf_handle = NULL_IDX;
	}

	success = success && (m_drawarea[0].surf_handle != NULL_IDX);

	if (success) {
		if (doScroll) {
			mgrPacker.getSurfaceInfo(m_drawarea[1].surf_handle,
									 m_drawarea[1].softwareBufTile,
									 m_drawarea[1].leftU,
									 m_drawarea[1].upV,
									 m_drawarea[1].rightU,
									 m_drawarea[1].bottomV,
									 m_drawarea[1].stepU,
									 m_drawarea[1].stepV);

		} else {
			m_drawarea[1].softwareBufTile = m_drawarea[0].softwareBufTile;
			m_drawarea[1].stepU			= m_drawarea[0].stepU;
			m_drawarea[1].stepV			= m_drawarea[0].stepV;
			m_drawarea[1].leftU			= m_drawarea[0].leftU;
			m_drawarea[1].upV			= m_drawarea[0].upV;
			m_drawarea[1].rightU		= m_drawarea[0].rightU;
			m_drawarea[1].bottomV		= m_drawarea[0].bottomV;
		}

		//
		// For now we allocate a seperate texture
		// But we could later on write a texture chunk allocator.
		//
		/*
		u32 realTexW = nearest2Pow(texW);
		u32 realTexH = nearest2Pow(texH);
		
		stepUPix = 1.0f / realTexW;
		stepVPix = 1.0f / realTexH;

		*/

		// this->m_textureX[0] = 0;
		// this->m_textureY[0] = 0;

		
		pSprA->m_pTexture = mgrPacker.getTextureUsage(m_drawarea[0].surf_handle);
		if (doScroll) {
			pSprB->m_pTexture = mgrPacker.getTextureUsage(m_drawarea[1].surf_handle);
		}
	}

#ifdef DEBUG_TEXTURE_PACKER
	// Failed : free everything.
	setIgnoreVirtualDoc(NULL);
#endif

	if (!success) {
		clearRessources(true, false);
	}

	this->renderContext.stride			= m_viewPortWidth; // in pixel
	this->renderContext.targetWidth		= m_viewPortWidth;
	this->renderContext.targetHeight	= m_viewPortHeight;

	m_bHasChanged = true;

	return success;
}

void CKLBNodeVirtualDocument::setViewPortPos(s32 x, s32 y) {
	if ((m_viewPortWidth == 0) || (m_viewPortHeight == 0)) {
		return;
	}

	if (x < 0) {
		x = 0;
	}

	if (y < 0) {
		y = 0;
	}

	// Non scrollable type -> Force no scroll.
	if (!m_bScroll) {
		x = 0;
		y = 0;
	}

	if (m_bDisplay) {
		if (!m_isVertical) {
			m_currTile	= x / m_viewPortWidth;
			m_scroll	= (x % m_viewPortWidth);
		} else {
			m_currTile	= y / m_viewPortHeight;
			m_scroll	= (y % m_viewPortHeight);
		}
		int currIdx = m_currTile & 1;
		m_up = currIdx;

		//printf("tile:%i pos:%i\n", m_currTile, m_scroll);

		m_posX = x;
		m_posY = y;

		if ((m_currTile != m_prevTile) || m_bHasChanged /* || (m_prevScroll != m_scroll) || (!m_bScroll) */) {
			if(m_bHasChanged) {
				m_bHasChanged = false;
			}

			if (m_bScroll) {

				if (m_currTile == m_prevTile + 1) {
					// Copy Next Tile to Curr Tile
					if (!m_isVertical) {
						setTargetSurface(1-currIdx, (m_currTile + 1) * m_viewPortWidth, 0);
					} else {
						setTargetSurface(1-currIdx, 0, (m_currTile + 1) * m_viewPortHeight);
					}
					renderDocument();
				} else
				if (m_currTile == m_prevTile - 1) {
					// Copy Curr Tile to Next Tile
					if (!m_isVertical) {
						setTargetSurface(currIdx, m_currTile * m_viewPortWidth, 0);
					} else {
						setTargetSurface(currIdx, 0, m_currTile * m_viewPortHeight);
					}
					renderDocument();
				} else /*if (m_currTile != m_prevTile)*/	// Complete refresh both.
				{
					// Redraw Both tile.
					if (!m_isVertical) {
						setTargetSurface(currIdx,  m_currTile      * m_viewPortWidth, 0);
						renderDocument();
						setTargetSurface(1 - currIdx, (m_currTile + 1) * m_viewPortWidth, 0);
						renderDocument();
					} else {
						setTargetSurface(currIdx, 0, m_currTile       * m_viewPortHeight);
						renderDocument();
						setTargetSurface(1 - currIdx, 0, (m_currTile + 1) * m_viewPortHeight);
						renderDocument();
					}
				}
			} else {
				setTargetSurface(currIdx, 0, m_currTile       * m_viewPortHeight);
				renderDocument();
			}
		}
		// Refresh only the XY and UV. Texture may NOT be updated.
		updateDynSprites(currIdx);
		if (m_bScroll) {
			updateDynSprites(1 - currIdx);
		}
		markUpMatrix();			// Recompute geometry.

		m_prevTile		= m_currTile;
		m_prevScroll	= m_scroll;
	} else {
		klb_assertAlways( "create document, CKLBNodeVirtualDocument::lock()/unlockDocument()");
	}
}

void CKLBNodeVirtualDocument::setDocumentSize	(u32 width, u32 height, bool scrollVertical) {
	m_documentWidth		= width;
	m_documentHeight	= height;
	m_isVertical		= scrollVertical;
	m_prevTile			= 0x7fff;
}

bool CKLBNodeVirtualDocument::createDocument	(u16 maxCommandCount, u8 format) {
	freeDocument();

	m_commandArray		= KLBNEWA(SDrawCommand,maxCommandCount);
	m_CurrentCommand	= 0;
	m_format			= format;
	if (m_commandArray) {
		m_commandMaxCount = maxCommandCount;
		return true;
	} else {
		m_commandMaxCount = 0;
		return false;
	}
}

void CKLBNodeVirtualDocument::freeDocument() {
	emptyDocument();
	KLBDELETEA(m_commandArray);
	m_commandArray = NULL;
	m_commandMaxCount = 0;
	m_bDisplay = true;
}

void CKLBNodeVirtualDocument::freeFont() {
	for (int n=0; n<5; n++) {
		if (font[n]) font[n]->release();
		font[n] = NULL;
	}
}

void CKLBNodeVirtualDocument::lockDocument() {
	klb_assert(m_bDisplay,		"Document is already locked");
	klb_assert(m_commandArray,	"CKLBNodeVirtualDocument::createDocument not called.");

	// Do nothing in our implementation.
	m_bDisplay = false;
}

void CKLBNodeVirtualDocument::emptyDocument() {
	for (u32 i = 0; i < m_CurrentCommand; ++i) {
		if (m_commandArray[i].command == DRAWTEXT) {
			VDocLine* line = static_cast<VDocLine*>(m_commandArray[i].ptr);
			KLBDELETE(line);
		}
	}
	m_CurrentCommand = 0;
	m_contentWidth = 0;
}

void CKLBNodeVirtualDocument::unlockDocument() {
	// --> Optimize data structure in optimized version.
	m_bDisplay      = true;
	m_bHasChanged   = true;
}

void CKLBNodeVirtualDocument::clear		(u32 fillColor) {
	m_bgColor		= convertARGB32_RGBA8(fillColor);
	m_bHasChanged   = true;
}

void CKLBNodeVirtualDocument::drawLine		(s16 x0, s16 y0, s16 x1,    s16 y1,     u32 color) {
	if (m_CurrentCommand < m_commandMaxCount) {
		SDrawCommand* drw = &m_commandArray[m_CurrentCommand++];
		drw->x0			= x0;
		drw->x1			= x1;
		drw->y0			= y0;
		drw->y1			= y1;
		drw->color		= convertARGB32_RGBA8(color);
		drw->command	= DRAWLINE;
	} else {
		klb_assertAlways("Reached max command in virtual document");
	}
}

void CKLBNodeVirtualDocument::drawRect		(s16 x0, s16 y0, u16 width, u16 height, u32 color) {
	if (m_CurrentCommand < m_commandMaxCount) {
		SDrawCommand* drw = &m_commandArray[m_CurrentCommand++];
		drw->x0			= x0;
		drw->x1			= x0 + width - 1;
		drw->y0			= y0;
		drw->y1			= y0 + height - 1;
		drw->color		= convertARGB32_RGBA8(color);
		drw->command	= DRAWRECT;
	} else {
		klb_assertAlways("Reached max command in virtual document");
	}
}

void CKLBNodeVirtualDocument::fillRect		(s16 x0, s16 y0, u16 width, u16 height, u32 color, bool fill) {
	if (m_CurrentCommand < m_commandMaxCount) {
		SDrawCommand* drw = &m_commandArray[m_CurrentCommand++];
		drw->x0			= x0;
		drw->x1			= x0 + width;
		drw->y0			= y0;
		drw->y1			= y0 + height;
		drw->color		= convertARGB32_RGBA8(color);
		if (fill) {
			drw->command = FILLRECTFORCE;	// Fill
		} else {
			drw->command = FILLRECT;			// Blend
		}
	} else {
		klb_assertAlways("Reached max command in virtual document");
	}
}

void CKLBNodeVirtualDocument::drawImage	(s16 x0, s16 y0, CKLBImageAsset* img, u8 Alpha) {
	if (img->getVertexCount() == 4) {
		if (m_CurrentCommand < m_commandMaxCount) {
			SDrawCommand* drw = &m_commandArray[m_CurrentCommand++];
			drw->x0			= x0;
			drw->y0			= y0;
			drw->ptr		= img;

			//
			// Preprocess image once to extract all information for
			// software rasterization process.
			//
			CKLBTextureAsset* pAsset = img->getTexture();
			float fx0; float fy0;
			float fx1; float fy1;
			img->getXY(0,&fx0,&fy0);
			img->getXY(2,&fx1,&fy1);
			for (int n=0; n < 4; n+=2) {
				float u; float v;
				img->getUV(n,&u,&v);			// Read UV vertex 0 and vertex 2
				s32 px = pAsset->m_width  * u;		// Get X,Y from UV
				s32 py = pAsset->m_height * v;

				if (n == 0) {
					drw->sx0		= px;
					drw->sy0		= py;
				} else {
					s32 dx = (s32)(fx1-fx0);
					s32 dy = (s32)(fy1-fy0);
					drw->x1			= x0 + dx;
					drw->y1			= y0 + dy;
					drw->sdx		= px - drw->sx0;
					drw->sdy		= py - drw->sy0;

					if ((drw->sdx == dx) || (drw->sdy == dy)) {
						// Normal
						drw->swap = false;
					} else if ((drw->sdy == dx) || (drw->sdx == dy)) {
						// Swap X,Y
						drw->swap = true;
					} else {
						// Error
						klb_assertAlways("Imcompatible Bitmap with 4 vertex");
					}
				}
			}

			drw->ptr		= img;
			drw->color		= Alpha;
			drw->command	= DRAWIMAGE; 
		} else {
			klb_assertAlways("Reached max command in virtual document");
		}
	} else {
		klb_assertAlways("Image has more than 4 vertex");
	}
}

void CKLBNodeVirtualDocument::drawTileImage(s16 x0, s16 y0, u16 width, u16 height, CKLBImageAsset* img, u8 Alpha) {
	if (m_CurrentCommand < m_commandMaxCount) {
		SDrawCommand* drw = &m_commandArray[m_CurrentCommand++];
		drw->x0			= x0;
		drw->x1			= x0 + width;		// NO -1
		drw->y0			= y0;
		drw->y1			= y0 + height;		// NO -1
		drw->ptr		= img;
		drw->color		= Alpha;
		drw->command	= DRAWIMAGETILED;
	} else {
		klb_assertAlways("Reached max command in virtual document");
	}
}

// Text measurement and draw command generation.
const char* CKLBNodeVirtualDocument::labelCut(const char* text, const char* suffix, void* face, u32 width) {
	// 9.11 measures the source before VDoc splits it into lines. Ignore weight
	// escapes when measuring glyphs but retain offsets into the original UTF-8.
	if (!face || !text || !suffix) return NULL;
	enum { MAX_POSITIONS = 500 };
	u32 advances[MAX_POSITIONS];
	const char* ends[MAX_POSITIONS];
	u32 count = 0;
	std::string glyphs;
	const char* p = text;
	for (int pos = 0; *p && pos < MAX_POSITIONS; ) {
		if (weightCode(p) >= 0) {
			p += 4;
			pos += 4;
			if (count) ends[count-1] = p;
			continue;
		}
		const char* start = p++;
		while ((*p & 0xc0) == 0x80) ++p;
		glyphs.append(start, p - start);
		ends[count++] = p;
		++pos;
	}
	FontRasterizer* font = static_cast<FontRasterizer*>(face);
	if (!count || !font->getTextAdvances(glyphs.c_str(), advances, count)) return NULL;
	u32 n = count;
	while (n && advances[n-1] >= (width << 6)) --n;
	if (n == count) return NULL;
	STextInfo metrics = {};
	font->getTextInfo(suffix, &metrics);
	// Both tests are strict. The original uses unsigned 26.6 arithmetic,
	// including when the suffix itself is wider than the available box.
	const u32 limit = (width - (u32)metrics.width) << 6;
	while (n && advances[n-1] >= limit) --n;
	return n ? ends[n-1] : text;
}

u16 CKLBNodeVirtualDocument::measureLabel(const char* text, void* face, STextInfo& info, int& extraHeight) {
	ParsedText parsed(text);
	extraHeight = parsed.extra;
	IPlatformRequest& platform = CPFInterface::getInstance().platform();
	platform.getTextInfo(" ", face, &info);
	info.width = 0;
	size_t commands = 1;
	for (size_t i = 0; i < parsed.lines.size(); ++i) {
		STextInfo metrics = {};
		platform.getTextInfo(parsed.lines[i].text.c_str(), face, &metrics);
		if (metrics.width > info.width) info.width = metrics.width;
		commands += 1 + parsed.lines[i].runs.size();
	}
	info.height += (parsed.lines.size()-1) * (info.ascent - info.descent);
	return (u16)(commands > 65535 ? 65535 : commands);
}

void CKLBNodeVirtualDocument::useNativeFont(bool enabled, int option) {
	if (m_nativeFont != enabled || m_fontOption != option) freeFont();
	m_nativeFont = enabled;
	m_fontOption = option;
}

void CKLBNodeVirtualDocument::setFont(u8 index, const char* name, u16 pixels) {
	if (index >= 5) return;
	if (font[index]) font[index]->release();
	font[index] = KLBNEWC(VDocFont, (pixels, name, m_nativeFont, m_fontOption));
	m_bHasChanged = true;
}

void CKLBNodeVirtualDocument::drawText(s16 x, s16 y, const char* text, u32 color, u8 index,
	u8 align, s16 width, int spacing, u32 shadow, s8 dx, s8 dy, float blur, ShadowPasses passes) {
	if (!text || !*text || index >= 5 || !font[index] || !font[index]->handle) return;
	ParsedText parsed(text);
	IPlatformRequest& platform = CPFInterface::getInstance().platform();
	VDocFont* face = font[index];
	STextInfo info = {};
	platform.getTextInfo(" ", face->handle, &info);
	const int original = int(info.ascent - info.descent);
	if (m_fit && width > 0) {
		float longest = 0;
		for (size_t i = 0; i < parsed.lines.size(); ++i) {
			platform.getTextInfo(parsed.lines[i].text.c_str(), face->handle, &info);
			if (info.width > longest) longest = info.width;
		}
		if (longest > width) {
			VDocFont* fitted = KLBNEWC(VDocFont, (face->size, face->hasName ? face->name.c_str() : NULL,
				face->options.useNative, face->options.nativeOption, width / longest));
			if (fitted && fitted->handle) face = fitted;
			else KLBDELETE(fitted);
		}
	}
	platform.getTextInfo(" ", face->handle, &info);
	const int scaled = int(info.ascent - info.descent);
	const int blur64 = blur > 8 ? 512 : (blur > 0 ? int(blur * 64) : 0);
	const int pad = (blur64 + 63) >> 6;
	const int extraY = (dy + pad > 0 ? dy + pad : 0) + (dy < pad ? pad - dy : 0);
	const int extraX = (dx + pad > 0 ? dx + pad : 0) + (dx < pad ? pad - dx : 0);
	const int advance = (m_fit > 1 ? scaled : original) + spacing + extraY;
	int top = y - ((original - scaled) >> 1) - (int)info.ascent;
	for (size_t i = 0; i < parsed.lines.size() && m_CurrentCommand < m_commandMaxCount; ++i, top += advance) {
		ParsedLine& src = parsed.lines[i];
		if (src.text.empty()) continue;
		platform.getTextInfo(src.text.c_str(), face->handle, &info);
		m_contentWidth = info.width;
		const int margin = width - int(info.width);
		int left = x + (align == 1 ? margin/2 : align == 2 ? margin : 0);
		VDocLine* line = KLBNEWC(VDocLine, (face, src.text));
		if (!line) break;
		line->ascent = (int)info.ascent;
		line->dx = dx; line->dy = dy; line->shadow = shadow;
		line->blur64 = blur64;
		line->passes = (passes == AUTO_SHADOW_PASSES && blur > 2.5f) ? 2 : 1;
		SDrawCommand& cmd = m_commandArray[m_CurrentCommand++];
		cmd.command = DRAWTEXT; cmd.ptr = line; cmd.color = color;
		cmd.x0 = left; cmd.x1 = left + int(info.width) + extraX;
		cmd.y0 = top; cmd.y1 = top + scaled + extraY;
		int cursor = left;
		size_t last = 0;
		for (size_t j = 0; j < src.runs.size() && m_CurrentCommand < m_commandMaxCount; ++j) {
			const WeightRun& run = src.runs[j];
			const size_t end = j+1 < src.runs.size() ? src.runs[j+1].start : src.text.size();
			if (last < run.start) {
				platform.getTextInfo(src.text.substr(last, run.start-last).c_str(), face->handle, &info);
				cursor += int(info.width);
			}
			platform.getTextInfo(src.text.substr(run.start, end-run.start).c_str(), face->handle, &info);
			const int start = cursor;
			cursor += int(info.width); last = end;
			if (!run.code || cursor <= start) continue;
			SDrawCommand& weight = m_commandArray[m_CurrentCommand++];
			weight.command = TEXTWEIGHT; weight.color = run.code;
			weight.x0 = start; weight.x1 = cursor;
			weight.y0 = parsed.lines.size() == 1 ? 0 : top - 1;
			weight.y1 = parsed.lines.size() == 1 ? m_documentHeight : cmd.y1 + 1;
		}
	}
	if (face != font[index]) face->release();
}
void CKLBNodeVirtualDocument::setTargetSurface(u8 index, s32 offsetX, s32 offsetY) {
	m_currBuff		= index;
	m_tileXStart	= offsetX;
	m_tileYStart	= offsetY;
	m_tileXEnd		= offsetX + m_viewPortWidth;
	m_tileYEnd		= offsetY + m_viewPortHeight;
}

void CKLBNodeVirtualDocument::setVertex(CKLBDynSprite* pSpr, u32 idx4, float x0, float y0, float u, float v) {
	x0 += m_alignOffsetX;
	y0 += m_alignOffsetY;

	// 012 345
	switch (idx4) {
	case 0:
		pSpr->setVertexXY(0, x0,y0);
		pSpr->setVertexUV(0, u ,v );
		break;
	case 1:
		pSpr->setVertexXY(1, x0,y0);
		pSpr->setVertexUV(1, u ,v );
		pSpr->setVertexXY(3, x0,y0);
		pSpr->setVertexUV(3, u ,v );
		break;
	case 2:
		pSpr->setVertexXY(4, x0,y0);
		pSpr->setVertexUV(4, u ,v );
		break;
	case 3:
		pSpr->setVertexXY(2, x0,y0);
		pSpr->setVertexUV(2, u ,v );
		pSpr->setVertexXY(5, x0,y0);
		pSpr->setVertexUV(5, u ,v );
		break;
	}
}

void CKLBNodeVirtualDocument::forceRefresh() {
	if (m_drawarea[0].surf_handle != NULL_IDX) {
		// Success.
		mgrPacker.getSurfaceInfo(m_drawarea[0].surf_handle,
								 m_drawarea[0].softwareBufTile,
								 m_drawarea[0].leftU,
								 m_drawarea[0].upV,
								 m_drawarea[0].rightU,
								 m_drawarea[0].bottomV,
								 m_drawarea[0].stepU,
								 m_drawarea[0].stepV);
		updateDynSprites(0);
		mgrPacker.updateTexture(m_drawarea[0].surf_handle);
	}
	
	if (m_drawarea[1].surf_handle != NULL_IDX) {
		mgrPacker.getSurfaceInfo(m_drawarea[1].surf_handle,
									m_drawarea[1].softwareBufTile,
									m_drawarea[1].leftU,
									m_drawarea[1].upV,
									m_drawarea[1].rightU,
									m_drawarea[1].bottomV,
									m_drawarea[1].stepU,
									m_drawarea[1].stepV);

		updateDynSprites(1);
		mgrPacker.updateTexture(m_drawarea[1].surf_handle);
	}
	
	markUpMatrixAndColor();
}

void CKLBNodeVirtualDocument::renderDocument() {
	// klb_assert((_CrtCheckMemory() != 0), "Heap Error !");

	if (!m_bDisplay)	{ return; }


	RenderContext* pCtx = &renderContext;
	// pCtx->pBuffer		= m_softwareBufferTile[m_currBuff];
	pCtx->pBuffer		= m_drawarea[m_currBuff].softwareBufTile;
	pCtx->offsetX		= m_tileXStart;
	pCtx->offsetY		= m_tileYStart;
	pCtx->format		= m_drawarea[m_currBuff].format;

	// Clipping absolute buffer coordinate.
	pCtx->setClip	(0, 0, m_viewPortWidth, m_viewPortHeight);

	// Force tile fill at current coordinate. (relative coordinate fill, different from absolute instruction)
	pCtx->fillRect	(	m_tileXStart,
						m_tileYStart,
						m_viewPortWidth  + m_tileXStart,
						m_viewPortHeight + m_tileYStart, m_bgColor, true);

	// Render at absolute coordinate.
	for (u32 n = 0; n < m_CurrentCommand; n++) {
		SDrawCommand* pDCom = &m_commandArray[n];
		s32 x0, x1, y0, y1;
		if(pDCom->x0 <= pDCom->x1) { x0 = pDCom->x0; x1 = pDCom->x1; } else { x0 = pDCom->x1; x1 = pDCom->x0; }
		if(pDCom->y0 <= pDCom->y1) { y0 = pDCom->y0; y1 = pDCom->y1; } else { y0 = pDCom->y1; y1 = pDCom->y0; }
	
		if (pDCom->command == DRAWTEXT || pDCom->command == TEXTWEIGHT) {
			x0 -= m_marqueeOffset;
			x1 -= m_marqueeOffset;
		}
		// x0 <= x1, y0 < y1
		if (
			 (x1 <=  m_tileXStart) || (x0 >= m_tileXEnd  )
			 ||
			 (y1 <=  m_tileYStart) || (y0 >= m_tileYEnd  )
		   )
		{
			// skip instruction.
			continue;
		}
		switch (m_commandArray[n].command) {
		default:
			klb_assertAlways("Unknow draw command.");
			break;
		case DRAWLINE:	pCtx->drawLine	(pDCom->x0,pDCom->y0, pDCom->x1, pDCom->y1, pDCom->color);	break;
		case DRAWRECT:	pCtx->drawRect	(pDCom->x0,pDCom->y0, pDCom->x1, pDCom->y1, pDCom->color);	break;
		case FILLRECT:	pCtx->fillRect	(pDCom->x0,pDCom->y0, pDCom->x1, pDCom->y1, pDCom->color, false); break;
		case FILLRECTFORCE
					:	pCtx->fillRect	(pDCom->x0,pDCom->y0, pDCom->x1, pDCom->y1, pDCom->color, true); break;
		case DRAWIMAGE: pCtx->drawImage	(pDCom->x0,pDCom->y0, pDCom, pDCom->color);	break;
		case DRAWTEXT:
			static_cast<VDocLine*>(pDCom->ptr)->render(*pCtx, x0, y0, pDCom->color);
			break;
		case TEXTWEIGHT:
			applyTextWeight(*pCtx, x0, y0, x1, y1, pDCom->color);
			break;
		case DRAWIMAGETILED:
			{
				// Set clip.
				pCtx->setClip(pDCom->x0, pDCom->y0, pDCom->x1, pDCom->y1);
				
				// Draw Images
				for (s32 y = 0; y < pDCom->y1; y += (pDCom->y1 - pDCom->y0)) {
					for (s32 x = 0; x < pDCom->x1; x += (pDCom->x1 - pDCom->x0)) {
						pCtx->drawImage	(x, y, pDCom, pDCom->color);
					}
				}

				// Restore clip
				pCtx->setClip(0,0,this->m_viewPortWidth,this->m_viewPortHeight);
			}
			break;
		}
	}

	updateDynSprites(0);
	updateDynSprites(1);
	mgrPacker.updateTexture(m_drawarea[0].surf_handle);
	mgrPacker.updateTexture(m_drawarea[1].surf_handle);
}

void CKLBNodeVirtualDocument::updateDynSprites(u8 currBuff) {
	VDOCDRAW * pDraw = &m_drawarea[currBuff];
	CKLBDynSprite* pSpr = pDraw->tile;

	if (pSpr) {
		if (m_up == currBuff) {
			//
			// Up clipping.
			//

			//
			// 4 Vertex numbering
			//
			// 0--1 /////////////////////
			// |  | <----- Top is clipped
			// 3--2
			//
			if (m_isVertical) {
				s32		remainV		= m_viewPortHeight - m_scroll;
				float	remainVF	= (float)remainV;
				float	vpWidthF	= (float)m_viewPortWidth;
				//
				// Dyn Sprite has 6 vertex. which are equiv to :
				//
				// 0---1/3 /////////////////////
				// |    | <----- Top is clipped
				//5/2---4

				float clipV = pDraw->upV + (m_scroll * pDraw->stepV);
				setVertex(pSpr,0, 0,		0,			pDraw->leftU,		clipV);
				setVertex(pSpr,1, vpWidthF,	0,			pDraw->rightU,		clipV);
				setVertex(pSpr,2, vpWidthF,	remainVF,	pDraw->rightU,		pDraw->bottomV);
				setVertex(pSpr,3, 0,		remainVF,	pDraw->leftU,		pDraw->bottomV);
			} else {
				// 0----1.3
				// |//|  |
				// |//|  |
				//5.2----4
				//   /|
				//   /|
				s32		remainH		= m_viewPortWidth - m_scroll;
				float	remainHF	= (float)remainH;
				float	vpHeightF	= (float)m_viewPortHeight;

				float clipU = pDraw->leftU + (m_scroll * pDraw->stepU);

				setVertex(pSpr,0, 0,		0,			clipU,					pDraw->upV);
				setVertex(pSpr,1, remainHF,	0,			pDraw->rightU,			pDraw->upV);
				setVertex(pSpr,2, remainHF,	vpHeightF,	pDraw->rightU,			pDraw->bottomV);
				setVertex(pSpr,3, 0,		vpHeightF,	clipU,					pDraw->bottomV);
			}
		} else {
			float	vpWidthF	= (float)m_viewPortWidth;
			float	vpHeightF	= (float)m_viewPortHeight;
			//
			// 0--1
			// |  | <----- Top is clipped
			// 3--2 /////////////////////
			//
			if (m_isVertical) {
				float	vOffsetF	= (float)(m_viewPortHeight - m_scroll);
				s32		remainV		= m_scroll;
				float	remainVF	= (float)remainV;

				float clipV = pDraw->upV + (remainVF * pDraw->stepV);

				setVertex(pSpr,0, 0,		vOffsetF,			  pDraw->leftU,		pDraw->upV);
				setVertex(pSpr,1, vpWidthF,	vOffsetF,			  pDraw->rightU,	pDraw->upV);
				setVertex(pSpr,2, vpWidthF,	vOffsetF + remainVF,  pDraw->rightU,	clipV);
				setVertex(pSpr,3, 0,		vOffsetF + remainVF,  pDraw->leftU,		clipV);
			} else {
				float	hOffsetF	= (float)(m_viewPortWidth - m_scroll);
				s32		remainH		= m_scroll;
				float	remainHF	= (float)remainH;

				float clipU = pDraw->leftU + (remainH * pDraw->stepU);

				setVertex(pSpr, 0, hOffsetF,			0,			pDraw->leftU,	pDraw->upV);
				setVertex(pSpr, 1, hOffsetF + remainHF,	0,			clipU,			pDraw->upV);
				setVertex(pSpr, 2, hOffsetF + remainHF,	vpHeightF,	clipU,			pDraw->bottomV);
				setVertex(pSpr, 3, hOffsetF,			vpHeightF,	pDraw->leftU,	pDraw->bottomV);
			}
		}

		pSpr->mark(CKLBDynSprite::MARK_CHANGE_UV | CKLBDynSprite::MARK_CHANGE_XY | FLAG_BUFFERSHIFT);
	}
}

void CKLBNodeVirtualDocument::setPriority(u32 renderPriority)
{
	CKLBRenderingManager& pRdrMgr = CKLBRenderingManager::getInstance();
	m_drawarea[0].tile->changeOrder(pRdrMgr, renderPriority);
	m_drawarea[1].tile->changeOrder(pRdrMgr, renderPriority);
}
