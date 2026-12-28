#pragma once
#include <windows.h>
#include <string>
namespace scanner {
// Session-local shared memory. Never block the order worker on the browser.
struct Bridge {
    HANDLE lock=CreateMutexW(nullptr,FALSE,L"Local\\stonkerScannerV1Lock");
    HANDLE file=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,4097,L"Local\\stonkerScannerV1");
    char *data=file?(char*)MapViewOfFile(file,FILE_MAP_WRITE,0,0,4097):nullptr;
    bool enter(DWORD timeout){
        if(!data || !lock)return false;
        DWORD r=WaitForSingleObject(lock,timeout);
        if(r==WAIT_ABANDONED)data[0]=0;
        return r==WAIT_OBJECT_0 || r==WAIT_ABANDONED;
    }
    bool put(const std::string &s){
        if(s.size()>4096 || !enter(50))return false;
        memcpy(data,s.c_str(),s.size()+1);
        ReleaseMutex(lock);
        return true;
    }
    std::string read(){
        if(!enter(0))return {};
        char buffer[4097];
        memcpy(buffer,data,4096);
        buffer[4096]=0;
        ReleaseMutex(lock);
        return buffer;
    }
    ~Bridge(){
        if(data)UnmapViewOfFile(data);
        if(file)CloseHandle(file);
        if(lock)CloseHandle(lock);
    }
};
}
