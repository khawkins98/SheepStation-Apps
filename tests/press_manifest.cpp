#include "../kit/SheepKit/PressReview.h"
#include "../apps/PressView/Manifest.h"
#include <cassert>

int main(){
    std::string header="Path\tKind\tChange\tData\tResource\tType\tCreator\tData SHA256\tResource SHA256\r";
    assert(reportHeader(header));
    assert(!reportHeader(""));
    assert(!reportHeader(header+"truncated"));
    assert(!reportHeader(header+std::string("\0\r",2)));
    assert(!reportHeader("Path\tKind\tChange\tData\tResource\tBad\r"));
    std::string v[]={"Art:Index","File","Resource","9","7","54455854","74747874",
                     std::string(64,'0'),std::string(64,'f')};
    assert(reportRow(v));
    assert(!pressAdvice("File","Same"));
    assert(!pressAdvice("Internal","Original"));
    for(auto alias:{"External","Unresolved","Alias chain"})assert(pressAdvice(alias,"Same"));
    for(auto change:{"Added","Resource","Data","Both forks","Metadata","Removed"}){
        v[2]=change;
        assert(reportRow(v)&&pressAdvice("File",change));
    }
    assert(!strcmp(pressAdvice("External","Removed"),pressAdvice("File","Removed")));
    v[2]="Lost";assert(!reportRow(v));v[2]="Resource";
    v[1]="Unknown";assert(!reportRow(v));v[1]="File";
    v[8][0]='g';assert(!reportRow(v));v[8][0]='A';
    v[3]="4294967295";assert(reportRow(v));
    v[3]="4294967296";assert(!reportRow(v));
    v[3]="-1";assert(!reportRow(v));
    v[1]="Folder";v[3]=v[4]="0";assert(!reportRow(v));
    for(int i=5;i<=8;i++)v[i].clear();
    assert(reportRow(v));
}
