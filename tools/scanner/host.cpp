#include "scanner/bridge.hpp"
#include <fcntl.h>
#include <io.h>
#include <cstdio>
int main(){
    _setmode(_fileno(stdin),_O_BINARY);
    _setmode(_fileno(stdout),_O_BINARY);
    scanner::Bridge bridge;
    unsigned n;
    while(fread(&n,4,1,stdin)==1 && n>=2 && n<=4098){
        std::string data(n,' ');
        if(fread(data.data(),1,n,stdin)!=n || data.front()!='"' || data.back()!='"')break;
        // Firefox sends a JSON string. Only the unescaped ASCII subset is valid.
        data=data.substr(1,n-2);
        if(data.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.- +e")!=std::string::npos || !bridge.put(data))break;
        n=4;
        if(fwrite(&n,4,1,stdout)!=1 || fwrite("true",1,4,stdout)!=4 || fflush(stdout))break;
    }
}
