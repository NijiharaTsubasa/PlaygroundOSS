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
#include "CommonDefine.h"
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
		if (m_userCtx.V1.status == m_userCtx.V1.undetected) {
			m_userCtx.V1.detectEncryption(reinterpret_cast<u8 *>(ptr), m_userCtx.offset);
		}
		for (int i = 0; i < length; i++) {
			if (m_userCtx.V1.status == m_userCtx.V1.encrypted) {
				reinterpret_cast<u8*>(ptr)[i] ^= reinterpret_cast<u8 *>(&(m_userCtx.current_key))[m_userCtx.V1.pos];
			}
			m_userCtx.V1.pos = (m_userCtx.V1.pos + 1) % 4;
			if (!m_userCtx.V1.pos) {
				m_userCtx.current_key = ((((m_userCtx.V1.salt + ((((m_userCtx.current_key << 16) | m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) << 16) | (((m_userCtx.V1.salt + (((m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) & 0xFF00) & 0xFFFF)) << 8) | ((((m_userCtx.V1.salt + ((((m_userCtx.current_key << 16) | m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) >> 16) | (m_userCtx.V1.salt + ((((m_userCtx.current_key << 16) | m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) & 0xFF0000) >> 8);
			}
			m_userCtx.offset++;
		}
		break;
	case 1:
		for (int i = 0; i < length; i++) {
			reinterpret_cast<u8*>(ptr)[i] ^= m_userCtx.V2.keysplit[m_userCtx.V2.ofs];
			bool is_1 = m_userCtx.V2.ofs == 1;
			m_userCtx.V2.ofs ^= 1;
			if (is_1) {
				m_userCtx.current_key = ((0x0041A7 * (m_userCtx.current_key >> 16)) >> 15) + (0xC1A70000 * (m_userCtx.current_key >> 16) & 0x7FFF0000) + 0x0041A7 * (m_userCtx.current_key & 0x00FFFF);
				if (m_userCtx.current_key > 0x7FFFFFFE) {
					m_userCtx.current_key -= 0x7FFFFFFF;
				}
				m_userCtx.V2.keysplit[0] = m_userCtx.current_key >> 23;
				m_userCtx.V2.keysplit[1] = (m_userCtx.current_key >> 15) & 0xFF;
			}
			m_userCtx.offset++;
		}
		break;
	case 2:
		for(int i = 0; i < length; i++) {
			reinterpret_cast<u8*>(ptr)[i] ^= (m_userCtx.current_key >> m_userCtx.V3.s);
			m_userCtx.current_key = (m_userCtx.current_key * m_userCtx.V3.m + m_userCtx.V3.a) & 0xFFFFFFFF;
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
	strcpy(tmp_name, ENC_FILENAME_PREFIX);
	strcat(tmp_name, tmp_name1);
	md5.update(tmp_name, length + strlen(ENC_FILENAME_PREFIX));
	const u8* result = md5.digest();
	KLBDELETEA(tmp_name);
	if (result[4] == 0xFF - hdr[0] && result[5] == 0xFF - hdr[1] && result[6] == 0xFF - hdr[2]) {
		m_useNew = 2;
		klb_assert(hdr[3] == 0x0C, "V3/V4 encryption with padding != 0x0C UNSUPPORTED!");
    const u8 subType = hdr[7];
    if (subType == 2) {
      m_userCtx.key = ((u32)result[8] << 24) | ((u32)result[9] << 16) | ((u32)result[10] << 8) | result[11];
      u8 i = (hdr[6] & 3) * 12;
      u8 init_key[] = ENC_V4_KEY;
      m_userCtx.V3.m = ((u32)init_key[i] << 24) | ((u32)init_key[i + 1] << 16) | ((u32)init_key[i + 2] << 8) | init_key[i + 3];
      m_userCtx.V3.a = ((u32)init_key[i + 4] << 24) | ((u32)init_key[i + 5] << 16) | ((u32)init_key[i + 6] << 8) | init_key[i + 7];
      m_userCtx.V3.s = ((u32)init_key[i + 8] << 24) | ((u32)init_key[i + 9] << 16) | ((u32)init_key[i + 10] << 8) | init_key[i + 11];
    }
    else {
      //感谢CYB大爷爷指出错误
      const u8 *tmp = hdr + 8;
      u32 key_rotate = ((u32)tmp[3] << 24) | ((u32)tmp[2] << 16) | ((u32)tmp[1] << 8) | tmp[0];
      key_rotate = ((key_rotate >> 0x18) & 0x3F) * 4;
      u8 init_key[] = ENC_V3_KEY;
      tmp = init_key + key_rotate;
      m_userCtx.key = ((u32)tmp[3] << 24) | ((u32)tmp[2] << 16) | ((u32)tmp[1] << 8) | tmp[0];
      m_userCtx.V3.m = ENC_V3_M;
      m_userCtx.V3.a = ENC_V3_A;
      m_userCtx.V3.s = ENC_V3_S;
    }
	}
	else if (result[4] == hdr[0] && result[5] == hdr[1] && result[6] == hdr[2] && result[7] == hdr[3]) {
		m_useNew = 1;
		m_userCtx.key = result[3] | ((result[2] | ((result[1] | ((result[0] & 0x7F) << 8)) << 8)) << 8);
		m_userCtx.V2.keysplit[0] = m_userCtx.key >> 23;
		m_userCtx.V2.keysplit[1] = (m_userCtx.key >> 15) & 0xFF;
		m_userCtx.V2.ofs = 0;
	} else {
		m_useNew = 0;
		m_userCtx.key = *(reinterpret_cast<const u32*>(result));
		m_userCtx.V1.salt = (length & 0x3F) + 1;
		m_userCtx.V1.pos = 0;
		const char* extname = strrchr(reinterpret_cast<const char*>(ptr), '.');
		if (extname && extname[1] == 'd' && extname[2] == 'b') {
			m_userCtx.V1.status = m_userCtx.V1.undetected;
		}
		else {
			m_userCtx.V1.status = m_userCtx.V1.plain; //只有db使用V1加密，其他全当作明文
		}
	}
  m_userCtx.current_key = m_userCtx.key;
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
			m_userCtx.V1.pos = 0;
		}
		for (; i < offset; i++) {
			m_userCtx.V1.pos = (m_userCtx.V1.pos + 1) % 4;
			if (!m_userCtx.V1.pos) {
				m_userCtx.current_key = ((((m_userCtx.V1.salt + ((((m_userCtx.current_key << 16) | m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) << 16) | (((m_userCtx.V1.salt + (((m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) & 0xFF00) & 0xFFFF)) << 8) | ((((m_userCtx.V1.salt + ((((m_userCtx.current_key << 16) | m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) >> 16) | (m_userCtx.V1.salt + ((((m_userCtx.current_key << 16) | m_userCtx.current_key & 0xFF00) << 8) | (((m_userCtx.current_key >> 16) | m_userCtx.current_key & 0xFF0000) >> 8))) & 0xFF0000) >> 8);
			}
		}
		break;
	case 1:
		if (i == 0) {
			m_userCtx.current_key = m_userCtx.key;
			m_userCtx.V2.ofs = 0;
		}
		for (; i < offset; i++) {
			bool is_1 = m_userCtx.V2.ofs == 1;
			m_userCtx.V2.ofs ^= 1;
			if (is_1) {
				m_userCtx.current_key = ((0x0041A7 * (m_userCtx.current_key >> 16)) >> 15) + (0xC1A70000 * (m_userCtx.current_key >> 16) & 0x7FFF0000) + 0x0041A7 * (m_userCtx.current_key & 0x00FFFF);
				if (m_userCtx.current_key > 0x7FFFFFFE) {
					m_userCtx.current_key -= 0x7FFFFFFF;
				}
			}
		}
		m_userCtx.V2.keysplit[0] = m_userCtx.current_key >> 23;
		m_userCtx.V2.keysplit[1] = (m_userCtx.current_key >> 15) & 0xFF;
		break;
	case 2:
		if (i == 0) {
			m_userCtx.current_key = m_userCtx.key;
		}
		for(; i < offset; i++) {
			m_userCtx.current_key = (m_userCtx.current_key * m_userCtx.V3.m + m_userCtx.V3.a) & 0xFFFFFFFF;
		}
		break;
	};
	m_userCtx.offset = offset;
}
