#include "Extract.h"
#include <stdio.h>
#include <string.h>
int main(int argc,char**argv){
 Plat::MountDrives();
 const char* arc=argc>1?argv[1]:"Hdd:\\amostras\\grande.zip.001";
 const char* out=argc>2?argv[2]:"Hdd:\\saida\\grande";
 const char* only=argc>3?argv[3]:"";
 ExtractJob* j=Job_Start(arc,out,ARC_ZIP,only);
 while(!j->finished){ Plat::SleepMs(200); printf("\r%llu/%llu %s", (unsigned long long)j->bytesDone,(unsigned long long)j->bytesTotal,Job_Current(j).c_str()); fflush(stdout);}
 printf("\nsuccess=%d done=%llu files=%d/%d err=%s\n",j->success,(unsigned long long)j->bytesDone,j->filesDone,j->filesTotal,Job_Error(j).c_str());
 int ok=j->success; Job_Free(j); return ok?0:1;
}
