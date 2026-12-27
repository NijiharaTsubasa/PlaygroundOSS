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
#include "assert.h"
#include <stdio.h>
#include <stdarg.h>

#include "CPFInterface.h"

#include "CiOSPlatform.h"

extern "C" {
void assertFunction(int line, const char* file, const char* msg,...) {
	va_list	argp;
	va_start(argp, msg);
	NSString *body = [[NSString alloc] initWithFormat:[NSString stringWithUTF8String:msg] arguments:argp];
	va_end(argp);

	NSString *alert_msg = [NSString stringWithFormat:@"Assert l.%i in %s : %@", line, file, body];
	[body release];
	NSLog(@"%@", alert_msg);
    
    CiOSPlatform * pPlatform = CiOSPlatform::getInstance();
    
    UIAlertView * alert = [[UIAlertView alloc] initWithTitle:@"Assertion"
                                                     message:alert_msg
                                                    delegate:pPlatform->m_pViewController
                                           cancelButtonTitle:@"abort"
                                           otherButtonTitles: nil];
    [alert show];
    [alert release];
    
}
    
void msgBox(char * log) {

}
}
