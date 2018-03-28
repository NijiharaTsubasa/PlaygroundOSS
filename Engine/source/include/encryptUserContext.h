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

struct SUserStruct {
	// Here add your custom information needed in the decrypter
	u32 key;
	u32 current_key;
  struct {
    u32 m;
    u32 a;
    u32 s;
  } V3;
	struct {
		u8 keysplit[2];
		char ofs;
	} V2;
	struct {
		u32 salt;
		char pos;
		enum { undetected, encrypted, plain } status;
		void detectEncryption(u8* buf, int pos) {
			if (this->status != this->undetected) {
				return;
			}
			buf = buf - pos;
			const char* c = "SQLite format 3";
			for (int i = 0; i < strlen(c); i++) {
				if (buf[i] != c[i]) {
					this->status = this->encrypted;
					return;
				}
			}
			this->status = this->plain;
		}
	} V1;
	int offset;
};
