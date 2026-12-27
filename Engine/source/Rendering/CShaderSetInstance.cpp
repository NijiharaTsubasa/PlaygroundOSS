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
#include "mem.h"

// TODO Would need later a CController only.
// #include "ApplicationFramework.h"

CShaderInstance::CShaderInstance() {
	// Do nothing.
}

CShaderInstance::~CShaderInstance() {
	// Do nothing.
}

//
// ShaderSetInstance
//

/** TODO RP : Shader System with controller implementation.
void CShaderInstance::updateByController(CController* pSrc) {
	for (s32 n=0; n < pSrc->m_componentCount; n++) {
		s32 select	= (pSrc->m_targetProperties>>5) & 0x1F;
		SHADER type = select & 0x10 ? PIXEL_SHADER : VERTEX_SHADER;
		if (pSrc->m_asFloat & (1<<n)) {
			setUniformF(type, select & 0xF, (GLfloat*)&pSrc->result[n]);
			n += (type-1);	// Skip vector size.
		} else {
			setUniformI(type, select & 0xF, (GLint*)&pSrc->result[n]);
		}
	}
}*/

CShaderInstance::SInternalParam* CShaderInstance::findUniform(SHADER type, s32 uniformID) {
	const bool vertex = type == VERTEX_SHADER;
	SInternalParam* params = vertex ? paramArrayUniformVertexShader : paramArrayUniformPixelShader;
	s32 count = (vertex ? m_pShaderSet->vertexShader : m_pShaderSet->pixelShader)->countUniform;
	for (s32 i = 0; i < count; ++i) if (params[i].vertexInfoID == uniformID) return &params[i];
	return NULL;
}

CShaderInstance::SInternalParam* CShaderInstance::findVertex(s32 vertexID) {
	for (s32 i = 0; i < m_pShaderSet->vertexShader->countStreamInfo; ++i) {
		if (paramArrayVertexVertexShader[i].vertexInfoID == vertexID) return &paramArrayVertexVertexShader[i];
	}
	return NULL;
}

void CShaderInstance::setUniformTexture(SHADER type, s32 uniformID, CTextureUsage* usage) {
	SInternalParam* param = findUniform(type, uniformID);
	if (param && (param->dType & 0x0F) == TEX2D) param->pTexture = usage;
}

void CShaderInstance::setUniformI(SHADER type, s32 uniformID, GLint* values) {
	SInternalParam* param = findUniform(type, uniformID);
	if (param && values && (param->dType & 0x0F) == VEC1I) param->values[0].i = *values;
}

void CShaderInstance::setUniformF(SHADER type, s32 uniformID, GLfloat* values) {
	
	SInternalParam* pArray = findUniform(type, uniformID);
	if (!pArray || !values) return;

	s32 size;
	switch (pArray->dType & 0x0F) {
	case VEC1F:			size = 1;	break;
	case VEC2:			size = 2;	break;
	case VEC3:			size = 3;	break;
	case VEC4:			size = 4;	break;
	case MMAT2:			size = 4;	break;
	case MMAT3:			size = 9;	break;
	case MMAT4:			size = 16;	break;
	default:			return;
	}

	memcpy32(pArray->values, values, sizeof(float)*size); 
}

void CShaderInstance::setConstantifyVertex(s32 vertexID, GLfloat* values) {
	
	SInternalParam* pArray = findVertex(vertexID);
	if (!pArray || !values) return;

	s32 size;
	switch (pArray->dType & 0x0F) {
	case VEC4BYTE:		size = 4;	break;
	case VEC1F:			size = 1;	break;
	case VEC2:			size = 2;	break;
	case VEC3:			size = 3;	break;
	case VEC4:			size = 4;	break;
	case MMAT2:			size = 4;	break;
	case MMAT3:			size = 9;	break;
	case MMAT4:			size = 16;	break;
	default:			size = 0;
	}
	
	pArray->isConstantifiedOrUniform = true;

	memcpy32(pArray->values, values, sizeof(float)*size);
}

void CShaderInstance::unConstantifyVertex(s32 vertexID) {
	
	SInternalParam* pArray = findVertex(vertexID);
	if (pArray) pArray->isConstantifiedOrUniform = false;
}
