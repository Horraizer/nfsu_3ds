#pragma once
#include <3ds.h>

// The SDK owns the handle after romfsMountFromFile. No launcher's 3DSX
// offsets or earlier game executable are part of the data format.
static Result mountCareer50(){
 Handle file=0;
 const char path[]="/3ds/UGData/career50.romfs";
 Result r=FSUSER_OpenFileDirectly(&file,ARCHIVE_SDMC,fsMakePath(PATH_EMPTY,""),
                                  fsMakePath(PATH_ASCII,path),FS_OPEN_READ,0);
 if(R_FAILED(r))return r;
 return romfsMountFromFile(file,0,"romfs");
}
