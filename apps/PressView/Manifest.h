#pragma once
#include <string>

// This validates the exported shape only. Report hashes are observations,
// never proof that the underlying files still match.
static inline bool reportHeader(const std::string& data){
    return data.find("Path\tKind\tChange\tData\tResource\tType\tCreator\tData SHA256\tResource SHA256\r")==0
        && data.back()=='\r' && data.find('\0')==std::string::npos;
}
static inline bool reportRow(const std::string* v){
    if(v[0].empty()||v[0].back()==':')return false;
    if(v[1]!="File"&&v[1]!="Folder"&&v[1]!="Internal"&&v[1]!="External"&&
       v[1]!="Alias chain"&&v[1]!="Unresolved")return false;
    if(v[2]!="Original"&&v[2]!="Same"&&v[2]!="Data"&&v[2]!="Resource"&&
       v[2]!="Metadata"&&v[2]!="Added"&&v[2]!="Removed"&&v[2]!="Both forks")return false;
    for(int i=3;i<=4;i++)
        if(v[i].empty()||v[i].size()>10||v[i].find_first_not_of("0123456789")!=std::string::npos||
           (v[i].size()==10&&v[i]>"4294967295"))return false;
    if(v[1]=="Folder")
        return v[3]=="0"&&v[4]=="0"&&v[5].empty()&&v[6].empty()&&v[7].empty()&&v[8].empty();
    for(int i=5;i<=8;i++)
        if(v[i].size()!=(i<7?8:64)||v[i].find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)return false;
    return true;
}
