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

#include "RenderingFramework.h"

CTextureUsage::CTextureUsage()
:samplingSetupDone(false) {
	// Do nothing.
}

CTextureUsage::~CTextureUsage() {
	// Do nothing.
}

//
// Texture usage.
//

void	CTextureUsage::init(CTextureBase* pTexture) {
	this->samplingSetupDone = false;
	mipmapRequested = false;
	minSampling = pTexture->pMaster->isMipmapped ? GL_LINEAR_MIPMAP_NEAREST : GL_LINEAR;
	maxSampling = GL_LINEAR;

	this->pTexture	= pTexture;
	this->pNext		= null;
	this->uMode		= GL_REPEAT;
	this->vMode		= GL_REPEAT;
}

void 	CTextureUsage::activate(s32 sampler) {
	// Select NEW(texture id.
	CTexture* pTexture = this->pTexture->pMaster;
	if (pTexture->isDoubleBuffered) {
		GLuint	textureID;
		
		if (pMgr->getFrame() != pTexture->frame) {
			// Texture IS double buffered
			if (pTexture->textureDoubleBuff == pTexture->activeTexture) {
				textureID = pTexture->texture;
			} else {
				textureID = pTexture->textureDoubleBuff;
			}
			pTexture->activeTexture = textureID;
			pTexture->frame = pMgr->getFrame();
		} else {
			textureID = pTexture->activeTexture;
		}
	}

	// Activate.
	pTexture->pMgr->assignSampler(this, sampler);
}

void CTextureUsage::requestMipmaps() {
	if (!pTexture->pMaster->isMipmapped) {
		mipmapRequested = true;
		samplingSetupDone = false;
	}
}

void	CTextureUsage::setSampling(SAMPLING minmode, SAMPLING magmode) {
	samplingSetupDone = false;
	maxSampling = (magmode & LINEAR) ? GL_LINEAR : GL_NEAREST;
	const bool linear = (minmode & LINEAR) != 0;
	if (!pTexture->pMaster->isMipmapped) {
		minSampling = linear ? GL_LINEAR : GL_NEAREST;
	} else if (minmode & BLEND_IFMIPMAP_BIT) {
		minSampling = linear ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR;
	} else {
		minSampling = linear ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST;
	}
}

void 	CTextureUsage::setWrapping(WRAPPING U_mode, WRAPPING V_mode) {
	GLenum mode;
	switch (U_mode) {
	case CLAMP_TO_EDGE:
#ifdef STD_OPENGL
		mode = GL_CLAMP;
#else
		mode = GL_CLAMP_TO_EDGE;
#endif
		break;
	/* Only in OpenGL 2.0 : Disabled for now.
	case MIRRORED:
		mode = GL_MIRRORED_REPEAT;
		break;
		*/
	default:
	case REPEAT:
		mode = GL_REPEAT;
		break;
	};

	this->uMode = mode;

	switch (V_mode) {
	case CLAMP_TO_EDGE:
#ifdef STD_OPENGL
		mode = GL_CLAMP;
#else
		mode = GL_CLAMP_TO_EDGE;
#endif
		break;
	/* Only in OpenGL 2.0 : Disabled for now.
	case MIRRORED:
		mode = GL_MIRRORED_REPEAT;
		break;*/
	default:
	case REPEAT:
		mode = GL_REPEAT;
		break;
	};

	this->vMode = mode;
}

