#pragma once
#include <string>

// This validates the exported shape only. Report hashes are observations,
// never proof that the underlying files still match.
static inline bool reportHeader(const std::string& data){
    return data.find("Path\tKind\tChange\tData\tResource\tType\tCreator\tData SHA256\tResource SHA256\r")==0
        && data.back()=='\r' && data.find('\0')==std::string::npos;
}
static inline bool reportRow(const std::string* v){
    if(v[0].empty()||v[1].empty()||v[2].empty())return false;
    for(int i=3;i<=4;i++)
        if(v[i].empty()||v[i].size()>10||v[i].find_first_not_of("0123456789")!=std::string::npos||
           (v[i].size()==10&&v[i]>"4294967295"))return false;
    if(v[1]=="Folder")
        return v[3]=="0"&&v[4]=="0"&&v[5].empty()&&v[6].empty()&&v[7].empty()&&v[8].empty();
    for(int i=5;i<=8;i++)
        if(v[i].size()!=(i<7?8:64)||v[i].find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)return false;
    return true;
}
