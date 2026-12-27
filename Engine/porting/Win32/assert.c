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
#include "assert_klb.h"
#include <Windows.h>
#include <stdio.h>
#include <stdlib.h>

void assertFunction(int line, const char* file, const char* msg,...) {
	va_list	argp;
	const char* header = "Assert l.%i in %s : \n";
	int prefix = _scprintf(header, line, file);
	va_start(argp, msg);
	int length = _vscprintf(msg, argp);
	va_end(argp);
	char* log = (prefix >= 0 && length >= 0) ? malloc((size_t)prefix + length + 1) : NULL;
	if (log) {
		snprintf(log, (size_t)prefix + 1, header, line, file);
		va_start(argp, msg);
		vsnprintf(log + prefix, (size_t)length + 1, msg, argp);
		va_end(argp);
	}
	MessageBox(NULL, log ? log : msg, "Assert", MB_OK);
	free(log);
#ifndef DEBUG_TOOL_EXTERNAL
	DebugBreak();
#else
	exit(1);
#endif
}

void msgBox(char* log) {
	MessageBox( NULL, log, "Sinc Error", MB_OK);
}
