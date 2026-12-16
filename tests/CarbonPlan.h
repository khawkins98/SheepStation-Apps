#ifndef CARBON_PLAN_H
#define CARBON_PLAN_H
/* A version resource alone never authorizes a move. Stock and Update mean
   the type, creator, version and both fork digests all matched. */
typedef enum { MissingFile, StockFile, UpdateFile, OtherFile } CarbonFile;
typedef enum { Blocked, Ready, Staged, Installed, Recover, Current } CarbonPlan;

static CarbonPlan planCarbon(CarbonFile active, CarbonFile backup, CarbonFile stage)
{
    if (active == StockFile && backup == MissingFile) {
        if (stage == MissingFile) return Ready;
        if (stage == UpdateFile) return Staged;
    }
    if (active == UpdateFile && stage == MissingFile) {
        if (backup == StockFile) return Installed;
        if (backup == MissingFile) return Current;
    }
    /* Either move sequence can leave the same interrupted layout. Recovery
       always returns to the known original and never overwrites a file. */
    if (active == MissingFile && backup == StockFile &&
        (stage == MissingFile || stage == UpdateFile)) return Recover;
    return Blocked;
}
#endif
