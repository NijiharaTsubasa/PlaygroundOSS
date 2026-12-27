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
#include <thread>
#include "CPFInterface.h"
#include "CUnZip.h"
#include <string.h>
#ifdef _WIN32
#include <Windows.h>
#endif
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <fcntl.h>

#define IsShiftJIS(x) ((BYTE)((x ^ 0x20) - 0xA1) <= 0x3B)

CUnZip::CUnZip()
: m_hUnzip  (0)
, m_wrfile(NULL)
, m_targetPath(NULL)
, m_extractFinish(true)
, m_hThread(NULL)
, m_finished_entry(0)
, m_bReady(false)
, m_entryOpen(false)
, m_error(0)
{
}

CUnZip::CUnZip(const char * zip_path) : CUnZip()
{
	Open(zip_path);
    memset(m_currentPath, 0, sizeof(m_currentPath));
}

CUnZip::~CUnZip()
{
	if (m_hThread) {
		IPlatformRequest& platform = CPFInterface::getInstance().platform();
		s32 status = 0;
		while (platform.watchThread(m_hThread, &status)) std::this_thread::yield();
		platform.deleteThread(m_hThread);
	}
	closeEntry();
	delete [] m_targetPath;
	if(m_hUnzip) unzClose(m_hUnzip);
}

void CUnZip::closeEntry()
{
	delete m_wrfile;
	m_wrfile = NULL;
	if (m_entryOpen && unzCloseCurrentFile(m_hUnzip) != UNZ_OK && !m_error) m_error = -1;
	m_entryOpen = false;
}

bool CUnZip::fail(int error)
{
	m_error = error;
	closeEntry();
	delete [] m_targetPath;
	m_targetPath = NULL;
	return false;
}

bool
CUnZip::Open(const char * zip_path)
{
	m_bReady = false;
	m_error = 0;
	m_hUnzip = unzOpen(zip_path);
	if (!m_hUnzip || unzGetGlobalInfo(m_hUnzip, &m_globalInfo) != UNZ_OK) return fail(-1);
	m_bReady = true;
	m_finished_entry = 0;
	return true;
}


bool
CUnZip::afterExtract(const char * /*extract_path*/, bool /*isDirectory*/, size_t /*size*/)
{
	return true;
}

bool
CUnZip::IsFileExist(const char * strFilename)
{
#ifdef _WIN32
	return GetFileAttributes(strFilename) != 0xffffffff;
#else
	struct stat st;
	int ret = stat(strFilename, &st);
	return (!ret) ? true : false;
#endif
}

bool
CUnZip::make_directory(const char * dir_name)
{
#ifdef _WIN32
	return CreateDirectory(dir_name, 0) ? true : false;
#else
	// 平成24年11月27日(火)
	// ディレクトリ下にファイル等を作成する権限がなかったため、適切な権限を付与するよう変更
	bool ret = (!mkdir(dir_name, 0755)) ? true : false;
    if (ret == true) {
        CPFInterface::getInstance().platform().excludePathFromBackup(dir_name);
    }
    return ret;
#endif
}

bool
CUnZip::CreateDirectoryReflex(const char * assetPath)
{
	const char * strPath = CPFInterface::getInstance().platform().getFullPath(assetPath);
	if (!strPath) return false;
	char * strSubPath = new char [ strlen(strPath) + 1 ];
	for (const char * p = strPath; *p; p++) {
		if (*p == '/') {
			int len = p - strPath + 1;
			strncpy(strSubPath, strPath, len);
			strSubPath[len] = 0;
			if (!IsFileExist(strSubPath)) {
				if (!make_directory(strSubPath)) {
					delete [] strSubPath;
					delete [] strPath;
					return false;
				}
			}
		}
	}
	delete [] strSubPath;
	delete [] strPath;
	return true;
}

bool
CUnZip::readCurrentFileInfo()
{
	if(!m_bReady) return fail(-1);

	bool bResult = (UNZ_OK == unzGetCurrentFileInfo(m_hUnzip, &m_fileInfo, m_currentPath, sizeof(m_currentPath), 0, 0, 0, 0));
	if (!bResult || !m_fileInfo.size_filename || m_fileInfo.size_filename >= sizeof(m_currentPath)) return fail(-2);
	m_currentPath[m_fileInfo.size_filename] = 0;
	m_lenPath = 0;
	if(bResult) {
		m_lenPath = strlen(m_currentPath);
		if (m_lenPath != m_fileInfo.size_filename) return fail(-2);
		for (int i = 0; i < m_lenPath; ++i) {
			if (m_currentPath[i] == '\\') m_currentPath[i] = '/';
		}
		// Only relative archive paths; Windows trims trailing dots and blanks.
		const char* part = m_currentPath;
		while (*part) {
			const char* slash = strchr(part, '/');
			const size_t len = slash ? (size_t)(slash - part) : strlen(part);
			if (!len || part[len-1] == '.' || part[len-1] == ' ' || memchr(part, ':', len)) return fail(-2);
			if (!slash) break;
			part = slash + 1;
		}
	}
	return bResult;
}

bool
CUnZip::extractCurrentFile(const char * extract_root)
{
	if(!m_bReady) return false;

	m_targetPath = new char [ strlen(extract_root) + 512 + 1 ];
	strcpy(m_targetPath, extract_root);
	strcat(m_targetPath, m_currentPath);
	if (!CreateDirectoryReflex(m_targetPath)) return fail(-9);
	m_extractFinish = true;

	// ディレクトリの場合
	if (m_currentPath[m_lenPath - 1] == '/') {
		// 展開後処理の呼び出し
		m_finished_entry++;
		afterExtract(m_targetPath, true, 0);
		if (m_targetPath) {
			delete [] m_targetPath;
			m_targetPath = NULL;
		}
		return true;
	}

	// ファイルの場合
	if (unzOpenCurrentFile(m_hUnzip) != UNZ_OK) return fail(-3);
	m_entryOpen = true;

	m_wrfile = CPFInterface::getInstance().platform().openTmpFile(m_targetPath);
	if(!m_wrfile) return fail(-4);

	// unzReadCurrentFile() は最初の一回のみ malloc() を呼ぶため、
	// その最初の一回はメインスレッドで実行してやる。
	unsigned char szBuffer[BUF_SIZE];
	int dwSizeRead;
	m_dwSizeWrite = 0;
    memset(szBuffer, 0, sizeof(szBuffer));
	if((dwSizeRead = unzReadCurrentFile(m_hUnzip, szBuffer, sizeof szBuffer)) > 0) {
		m_dwSizeWrite += m_wrfile->writeTmp(szBuffer, dwSizeRead);
		if (m_dwSizeWrite != (unsigned long)dwSizeRead) return fail(-5);
        memset(szBuffer, 0, sizeof(szBuffer));
	}
	if (dwSizeRead < 0) return fail(-5);

	// この段階で展開が終了していたら、わざわざ別スレッドを立ち上げる必要はない。
	if(m_dwSizeWrite == m_fileInfo.uncompressed_size) {
		return true;
	}

	// 展開はこれから別スレッドで行う。スレッド立ち上げ前に展開終了ステータスを false にする
	m_extractFinish = false;
	IPlatformRequest& pForm = CPFInterface::getInstance().platform();
	m_hThread = pForm.createThread(CUnZip::ThreadExtractEntry, this);
	if (!m_hThread) return fail(-6);

	return true;
}

bool
CUnZip::isFinishExtract()
{
	if (!m_entryOpen) return true; // Directory already counted in extractCurrentFile.
	if(!m_extractFinish) {
		// 展開が終了していない場合はスレッドをウォッチ
		s32 status = 0;
		IPlatformRequest& pForm = CPFInterface::getInstance().platform();
		bool result = pForm.watchThread(m_hThread, &status);
        if(result) { return false; }    // thread は実行中
		pForm.deleteThread(m_hThread);
		m_hThread = NULL;
		m_extractFinish = true;
		if (status != 0) m_error = -5;
	}

	if (m_dwSizeWrite != m_fileInfo.uncompressed_size) m_error = -5;
	closeEntry();
	if (m_error) {
		fail(m_error);
		return true;
	}
	// 展開後処理呼び出し
	m_finished_entry++;
	afterExtract(m_targetPath, false, m_dwSizeWrite);
    if (m_targetPath) {
        DEBUG_PRINT("[unzip] m_targetpath delete %s", m_targetPath);
        delete [] m_targetPath;
        m_targetPath = NULL;
    }
	return true;
}

s32
CUnZip::ThreadExtract(void * /* hThread */, void * /*data*/)
{
	unsigned char szBuffer[BUF_SIZE];
	int dwSizeRead;
    memset(szBuffer, 0, sizeof(szBuffer));
    while ((dwSizeRead = unzReadCurrentFile(m_hUnzip, szBuffer, sizeof szBuffer)) > 0) {
		if (m_wrfile->writeTmp(szBuffer, dwSizeRead) != (size_t)dwSizeRead) return -5;
		m_dwSizeWrite += dwSizeRead;
        memset(szBuffer, 0, sizeof(szBuffer));
	}
	if (dwSizeRead < 0) return -5;

	// 展開が終わったのでスレッド終了
	return 0;
}

s32
CUnZip::ThreadExtractEntry(void * hThread, void * data)
{
	CUnZip * pUnZip = (CUnZip *)data;
	return pUnZip->ThreadExtract(hThread, data);
}

bool
CUnZip::gotoNextFile()
{
    if(!m_bReady) { return false; }
	const int status = unzGoToNextFile(m_hUnzip);
	if (status != UNZ_OK && status != UNZ_END_OF_LIST_OF_FILE) return fail(-2);
	return status == UNZ_OK;
}

bool
CUnZip::unCompress(const char * extract_root)
{
    if(!m_bReady) { return false; }
	do {
		if(!readCurrentFileInfo()) {
			return false;
		}
		if (!extractCurrentFile(extract_root)) return false;
		while (!isFinishExtract()) std::this_thread::yield();
		if (m_error) return false;
	} while (gotoNextFile());

	return !m_error;
}
