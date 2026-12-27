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
#include "CKLBJsonItem.h"
#include "CKLBUtility.h"
#include "../../libs/JSonParser/api/yajl_parse.h"
#include "../../libs/JSonParser/api/yajl_gen.h"

#include "CPFInterface.h"
#include <string.h>

CKLBJsonItem::CKLBJsonItem(CKLBJsonItem * pParent)
: m_pParent     (pParent)
, m_child_begin (NULL)
, m_child_end   (NULL)
, m_prev        (NULL)
, m_next        (NULL)
, m_key         (NULL)
, m_type        (J_NULL)
{
	if(m_pParent) {
		m_prev = m_pParent->m_child_end;
		if(m_prev) {
			m_prev->m_next = this;
		} else {
			m_pParent->m_child_begin = this;
		}
		m_pParent->m_child_end = this;
	}
	memset(&m_value, 0, sizeof(union VAR));
}

CKLBJsonItem::~CKLBJsonItem()
{
	// 自身の子を削除する
	CKLBJsonItem * pItem = m_child_begin;
	CKLBJsonItem * pNext;
	while(pItem) {
		pNext = pItem->m_next;
		KLBDELETE(pItem);
		pItem = pNext;
	}

	// 兄弟から抜ける
	if(m_prev) {
		m_prev->m_next = m_next;
	} else {
		if(m_pParent) m_pParent->m_child_begin = m_next;
	}
	if(m_next) {
		m_next->m_prev = m_prev;
	} else {
		if(m_pParent) m_pParent->m_child_end = m_prev;
	}

	// キーを破棄する
	KLBDELETEA(m_key);

	// 自身のtypeがJ_STRINGであれば、その領域を破棄する
	if(m_type == J_STRING) {
		KLBDELETEA(m_value.s);
	}
}

bool
CKLBJsonItem::setKey(const char * keyname)
{
	m_key = CKLBUtility::copyString(keyname);
    if(!m_key) { return false; }
	return true;
}

CKLBJsonItem *
CKLBJsonItem::searchChild(const char * key)
{
	CKLBJsonItem * pItem = m_child_begin;
    while(pItem && strcmp(pItem->m_key, key)) { pItem = pItem->m_next; }
	return pItem;
}


CKLBJsonItem *
CKLBJsonItem::ReadJsonData(const char * json_string, u32 json_size)
{
	static yajl_callbacks callbacks = { 
		CKLBJsonItem::read_null,  
		CKLBJsonItem::read_boolean,  
		CKLBJsonItem::read_int,  
		CKLBJsonItem::read_double,  
		null,  
		CKLBJsonItem::read_string,  
		CKLBJsonItem::read_start_map,  
		CKLBJsonItem::read_map_key,  
		CKLBJsonItem::read_end_map,  
		CKLBJsonItem::read_start_array,  
		CKLBJsonItem::read_end_array
	};
	JSON_State state = {};
	yajl_handle hand = yajl_alloc(&callbacks, NULL, &state);
	if (!hand) return NULL;
	yajl_config(hand, yajl_allow_comments, 1);
	u32 size = json_size ? json_size : strlen(json_string);
	yajl_status stat = yajl_parse(hand, (const unsigned char *)json_string, size);
	// Numbers at EOF may only be delivered by the final parser callback.
	if (stat == yajl_status_ok) stat = yajl_complete_parse(hand);
	yajl_free(hand);
	if (stat != yajl_status_ok) {
		KLBDELETE(state.pFirst);
		return NULL;
	}
	return state.pFirst;
}

CKLBJsonItem * CKLBJsonItem::beginValue(JSON_State * state, JSON_TYPE type)
{
	// Map keys already allocated a node. Arrays and root values need a new one.
	CKLBJsonItem * item = state->pCurrent;
	if (!item) item = KLBNEWC(CKLBJsonItem, (state->pParent));
	if (!state->pFirst) state->pFirst = item;
	state->pCurrent = NULL;
	item->m_type = type;
	return item;
}


int
CKLBJsonItem::read_null(void * ctx)
{
	JSON_State * pState = (JSON_State *)ctx;
	beginValue(pState, J_NULL);
	return 1;
}

int
CKLBJsonItem::read_boolean(void * ctx, int boolean)
{
	JSON_State * pState = (JSON_State *)ctx;
	beginValue(pState, J_BOOLEAN)->m_value.b = boolean != 0;
	return 1;
}

int
CKLBJsonItem::read_int(void * ctx, long long integerVal)
{
	JSON_State * pState = (JSON_State *)ctx;
	beginValue(pState, J_INT)->m_value.i = integerVal;
	return 1;
}

int
CKLBJsonItem::read_double(void * ctx, double doubleVal)
{
	JSON_State * pState = (JSON_State *)ctx;
	beginValue(pState, J_DOUBLE)->m_value.d = doubleVal;
	return 1;
}

int
CKLBJsonItem::read_string(void * ctx, const unsigned char * stringVal, size_t stringLen, int /*cte_pool*/)
{
	JSON_State * pState = (JSON_State *)ctx;

	char * buf = KLBNEWA(char, stringLen + 1);
	strncpy(buf, (const char *)stringVal, stringLen);
	buf[stringLen] = 0;

	beginValue(pState, J_STRING)->m_value.s = buf;
	return 1;
}

int
CKLBJsonItem::read_start_map(void * ctx, unsigned int /*size*/)
{
	JSON_State * pState = (JSON_State *)ctx;
	pState->pParent = beginValue(pState, J_MAP);
	return 1;
}

int
CKLBJsonItem::read_map_key(void * ctx, const unsigned char * stringVal, size_t stringLen, int /*cte_pool*/)
{
	JSON_State * pState = (JSON_State *)ctx;

	CKLBJsonItem * pItem = KLBNEWC(CKLBJsonItem, (pState->pParent));
	pState->pCurrent = pItem;
	char * key = KLBNEWA(char, stringLen + 1);
	if (!key) return 0;
	memcpy(key, stringVal, stringLen);
	key[stringLen] = 0;
	pItem->m_key = key;

	return 1;
}

int
CKLBJsonItem::read_end_map(void * ctx)
{
	JSON_State * pState = (JSON_State *)ctx;

	pState->pCurrent = pState->pParent;
	pState->pParent  = pState->pCurrent->m_pParent;
	pState->pCurrent = NULL;

	return 1;
}

int
CKLBJsonItem::read_start_array(void * ctx, unsigned int /*size*/)
{
	JSON_State * pState = (JSON_State *)ctx;
	pState->pParent = beginValue(pState, J_ARRAY);
	return 1;
}

int
CKLBJsonItem::read_end_array(void * ctx)
{
	JSON_State * pState = (JSON_State *)ctx;

	pState->pCurrent = pState->pParent;
	pState->pParent  = pState->pCurrent->m_pParent;
	pState->pCurrent = NULL;

	return 1;
}
