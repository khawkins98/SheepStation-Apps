#include "CarbonPlan.h"
#include <assert.h>

int main(void)
{
    int available = 0;
    for (int i=0; i<4; ++i)
        for (int j=0; j<4; ++j)
            for (int k=0; k<4; ++k)
                available += planCarbon(i,j,k) != Blocked;
    assert(available == 6);
    assert(planCarbon(StockFile,MissingFile,MissingFile) == Ready);
    assert(planCarbon(StockFile,MissingFile,UpdateFile) == Staged);
    assert(planCarbon(UpdateFile,StockFile,MissingFile) == Installed);
    assert(planCarbon(UpdateFile,MissingFile,MissingFile) == Current);
    assert(planCarbon(MissingFile,StockFile,UpdateFile) == Recover);
    assert(planCarbon(MissingFile,StockFile,MissingFile) == Recover);
}
