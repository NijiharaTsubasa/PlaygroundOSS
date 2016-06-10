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
// ---------------------------------------------------------------
#include <string.h>
#include "encryptFile.h"
#include "md5.hpp"
/*!
    @brief  コンストラクタ
 */
CDecryptBaseClass::CDecryptBaseClass()
: m_decrypt	(false)
, m_useNew	(0)
{
	// User context.
	// m_userCtx.members = initValue
}

/*!
    @brief  複合化
    @param[in]  void* ptr       暗号化されたデータ
    @param[in]  u32 length      データの長さ
    @return     void
 */
void CDecryptBaseClass::decrypt(void* ptr, u32 length) {
	switch (m_useNew) {
	case 0:
		if (m_userCtx.Type0.status == m_userCtx.Type0.undetected) {
			m_userCtx.Type0.detectEncryption(reinterpret_cast<u8 *>(ptr), m_userCtx.offset);
		}
		for (int i = 0; i < length; i++) {
			if (m_userCtx.Type0.status == m_userCtx.Type0.encrypted) {
				reinterpret_cast<u8*>(ptr)[i] ^= reinterpret_cast<u8 *>(&(m_userCtx.current_key))[m_userCtx.Type0.pos];
			}
			m_userCtx.Type0.pos = (m_userCtx.Type0.pos + 1) % 4;
			if (!m_userCtx.Type0.pos) {
				m_userCtx.current_key = ((((m_userCtx.Type0.salt + ((((m_userCtx.current_key << 16) | m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) << 16) | (((m_userCtx.Type0.salt + (((m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) & 0xFF00) & 0xFFFF)) << 8) | ((((m_userCtx.Type0.salt + ((((m_userCtx.current_key << 16) | m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) >> 16) | (m_userCtx.Type0.salt + ((((m_userCtx.current_key << 16) | m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) & 0xFF0000) >> 8);
			}
			m_userCtx.offset++;
		}
		break;
	case 1:
		for (int i = 0; i < length; i++) {
			reinterpret_cast<u8*>(ptr)[i] ^= m_userCtx.Type1.keysplit[m_userCtx.Type1.ofs];
			bool is_1 = m_userCtx.Type1.ofs == 1;
			m_userCtx.Type1.ofs ^= 1;
			if (is_1) {
				m_userCtx.current_key = ((0x0041A7 * (m_userCtx.current_key >> 16)) >> 15) + (0xC1A70000 * (m_userCtx.current_key >> 16) & 0x7FFF0000) + 0x0041A7 * (m_userCtx.current_key & 0x00FFFF);
				if (m_userCtx.current_key > 0x7FFFFFFE) {
					m_userCtx.current_key -= 0x7FFFFFFF;
				}
				m_userCtx.Type1.keysplit[0] = m_userCtx.current_key >> 23;
				m_userCtx.Type1.keysplit[1] = (m_userCtx.current_key >> 15) & 0xFF;
			}
			m_userCtx.offset++;
		}
		break;
	case 2:
		for(int i = 0; i < length; i++) {
			reinterpret_cast<u8*>(ptr)[i] ^= (m_userCtx.current_key >> 24);
			m_userCtx.current_key = (m_userCtx.current_key * 0x000343FD + 0x00269EC3) & 0xFFFFFFFF;
			m_userCtx.offset++;
		}
		break;
	};
}

/*!
    @brief  複合化準備
    @param[in]  const u8* ptr   ファイルパス
    @return     void
 */
u32 CDecryptBaseClass::decryptSetup(const u8* ptr, const u8* hdr) {
	m_decrypt = true;
	//判断是不是Type2
	MD5 md5;
	char* tmp_name1 = strrchr((char*)ptr, '/') + 1;
	if (tmp_name1 == (char*)1) {
		tmp_name1 = strrchr((char*)ptr, '\\') + 1;
	}
	if (tmp_name1 == (char*)1) {
		tmp_name1 = (char*)ptr;
	}
	int length = strlen(tmp_name1);
	char* tmp_name = KLBNEWA(char, length + 6);
	strcpy(tmp_name, "Hello");
	strcat(tmp_name, tmp_name1);
	md5.update(tmp_name, length + 5);
	const u8* result = md5.digest();
	KLBDELETEA(tmp_name);
	if (result[4] == 0xFF - hdr[0] && result[5] == 0xFF - hdr[1] && result[6] == 0xFF - hdr[2]) {
		//Type2
		m_useNew = 2;
		klb_assert(hdr[3] == 0x0C, "Type 2 encryption with padding != 0x0C UNSUPPORTED!");
		//感谢CYB大爷爷指出错误
		const u8 *tmp = hdr + 8;
		u32 key_rorate = ((u32)tmp[3] << 24) | ((u32)tmp[2] << 16) | ((u32)tmp[1] << 8) | tmp[0];
		key_rorate = ((key_rorate >> 0x18) & 0x3F) * 4;
		u8 init_key[256] = {0x29, 0x00, 0x23, 0x48, 0xbe, 0x18, 0x84, 0x67, 0xe1, 0x4a, 0x6c, 0x3d, 0xd6, 0x2c, 0xae, 0x72, 0x52, 0x69, 0x90, 0x5f, 0x49, 0x16, 0xf1, 0x6d, 0xf1, 0x5a, 0xbb, 0x41, 0xe9, 0x26, 0xeb, 0x01, 0xb3, 0x0b, 0xa6, 0x2e, 0xdb, 0x12, 0x3c, 0x15, 0x87, 0x7e, 0x0c, 0x39, 0x3e, 0x0f, 0x99, 0x00, 0x24, 0x01, 0x5e, 0x30, 0x0d, 0x44, 0x1c, 0x49, 0x06, 0x4d, 0xb7, 0x4d, 0x47, 0x15, 0xde, 0x54, 0xb3, 0x39, 0x12, 0x2d, 0x4d, 0x07, 0xc8, 0x4d, 0x43, 0x64, 0xbb, 0x66, 0x8b, 0x42, 0xa6, 0x26, 0x1f, 0x70, 0x03, 0x5d, 0x5a, 0x7a, 0x7d, 0x76, 0x09, 0x45, 0x38, 0x12, 0x25, 0x3b, 0x1f, 0x1e, 0x5d, 0x6e, 0xd4, 0x1a, 0xcb, 0x63, 0xfc, 0x6b, 0x96, 0x7f, 0xf5, 0x7f, 0x45, 0x4e, 0x3b, 0x32, 0x13, 0x22, 0x0d, 0x26, 0x89, 0x6b, 0x0a, 0x03, 0x1c, 0x30, 0xdb, 0x0b, 0xae, 0x56, 0x32, 0x07, 0x20, 0x01, 0x9a, 0x75, 0x50, 0x23, 0xee, 0x22, 0x40, 0x4b, 0x78, 0x58, 0x36, 0x6b, 0xfd, 0x5c, 0x12, 0x3e, 0x49, 0x1a, 0x32, 0x5f, 0xf6, 0x3b, 0x9e, 0x3a, 0x7d, 0x79, 0x49, 0x5f, 0xdc, 0x0d, 0xad, 0x4c, 0x4f, 0x31, 0x14, 0x5e, 0xf2, 0x4d, 0x44, 0x49, 0x40, 0x2e, 0x66, 0x13, 0xd0, 0x1c, 0x6b, 0x36, 0xc4, 0x66, 0x30, 0x42, 0xb7, 0x7e, 0x32, 0x60, 0x3b, 0x2c, 0xa1, 0x15, 0x22, 0x54, 0xf6, 0x3e, 0x22, 0x08, 0x91, 0x59, 0x9d, 0x40, 0xe1, 0x12, 0x8b, 0x79, 0x1f, 0x12, 0xda, 0x73, 0xb0, 0x58, 0xca, 0x26, 0x99, 0x36, 0x02, 0x09, 0xb9, 0x7b, 0x72, 0x57, 0x9d, 0x13, 0x49, 0x70, 0x2c, 0x69, 0x80, 0x4a, 0x7e, 0x18, 0xc5, 0x16, 0x99, 0x68, 0xd5, 0x3c, 0xe9, 0x13, 0x80, 0x40, 0xb2, 0x5d, 0xea, 0x33, 0xc9, 0x23, 0xcc, 0x48, 0x53, 0x57, 0xbf, 0x60, 0x67, 0x5c, 0xd6, 0x3c};
		tmp = init_key + key_rorate;
		m_userCtx.key = ((u32)tmp[3] << 24) | ((u32)tmp[2] << 16) | ((u32)tmp[1] << 8) | tmp[0];
		m_userCtx.current_key = m_userCtx.key;
	}
	else if (result[4] == hdr[0] && result[5] == hdr[1] && result[6] == hdr[2] && result[7] == hdr[3]) {
		m_useNew = 1;
		m_userCtx.key = result[3] | ((result[2] | ((result[1] | ((result[0] & 0x7F) << 8)) << 8)) << 8);
		m_userCtx.current_key = m_userCtx.key;
		m_userCtx.Type1.keysplit[0] = m_userCtx.current_key >> 23;
		m_userCtx.Type1.keysplit[1] = (m_userCtx.current_key >> 15) & 0xFF;
		m_userCtx.Type1.ofs = 0;
	} else {
		m_useNew = 0;
		m_userCtx.key = *(reinterpret_cast<const u32*>(result));
		m_userCtx.current_key = m_userCtx.key;
		m_userCtx.Type0.salt = (length & 0x3F) + 1;
		m_userCtx.Type0.pos = 0;
		const char* extname = strrchr(reinterpret_cast<const char*>(ptr), '.');
		if (extname && extname[1] == 'd' && extname[2] == 'b') {
			m_userCtx.Type0.status = m_userCtx.Type0.undetected;
		}
		else {
			m_userCtx.Type0.status = m_userCtx.Type0.plain; //只有db使用Type0加密，其他全当作明文
		}
	}
	m_userCtx.offset=0;
	return m_useNew;
}

void CDecryptBaseClass::gotoOffset(u32 offset) {
	// Recompute and update your encryption context if we jump at a certain position into the encrypted stream.
	// gotoOffset is ALWAYS called BEFORE decrypt if a jump in the decoding stream occurs.
	int i;
	if (m_userCtx.offset == offset) {
		return;
	}
	else if (m_userCtx.offset < offset) {
		i = m_userCtx.offset;
	} else {
		i = 0;
	}
	switch (m_useNew) {
	case 0:
		if (i == 0) {
			m_userCtx.current_key = m_userCtx.key;
			m_userCtx.Type0.pos = 0;
		}
		for (; i < offset; i++) {
			m_userCtx.Type0.pos = (m_userCtx.Type0.pos + 1) % 4;
			if (!m_userCtx.Type0.pos) {
				m_userCtx.current_key = ((((m_userCtx.Type0.salt + ((((m_userCtx.current_key << 16) | m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) << 16) | (((m_userCtx.Type0.salt + (((m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) & 0xFF00) & 0xFFFF)) << 8) | ((((m_userCtx.Type0.salt + ((((m_userCtx.current_key << 16) | m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) >> 16) | (m_userCtx.Type0.salt + ((((m_userCtx.current_key << 16) | m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) & 0xFF0000) >> 8);
			}
		}
		break;
	case 1:
		if (i == 0) {
			m_userCtx.current_key = m_userCtx.key;
			m_userCtx.Type1.ofs = 0;
		}
		for (; i < offset; i++) {
			bool is_1 = m_userCtx.Type1.ofs == 1;
			m_userCtx.Type1.ofs ^= 1;
			if (is_1) {
				m_userCtx.current_key = ((0x0041A7 * (m_userCtx.current_key >> 16)) >> 15) + (0xC1A70000 * (m_userCtx.current_key >> 16) & 0x7FFF0000) + 0x0041A7 * (m_userCtx.current_key & 0x00FFFF);
				if (m_userCtx.current_key > 0x7FFFFFFE) {
					m_userCtx.current_key -= 0x7FFFFFFF;
				}
			}
		}
		m_userCtx.Type1.keysplit[0] = m_userCtx.current_key >> 23;
		m_userCtx.Type1.keysplit[1] = (m_userCtx.current_key >> 15) & 0xFF;
		break;
	case 2:
		if (i == 0) {
			m_userCtx.current_key = m_userCtx.key;
		}
		for(; i < offset; i++) {
			m_userCtx.current_key = (m_userCtx.current_key * 0x000343FD + 0x00269EC3) & 0xFFFFFFFF;
		}
		break;
	};
	m_userCtx.offset = offset;
}
