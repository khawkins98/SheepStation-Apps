#include "LabKit.h"
#include "Platinum.h"
#include "Install.h"
#include "Transfer.h"
#include "Reveal.h"

typedef struct {
    const char *name;
    int folder;
    OSType type, creator;
    LONGINT size[2];
    const char *hash[2];
} Entry;
#include "InstallPlan.h"

enum { Choose = 1, Install, Verify, Stop, Show, Width = 532, Height = 312,
       Files = sizeof plan / sizeof *plan, Folders = sizeof folders / sizeof *folders };
#define PRODUCT "Sheep Applications"

static Folder parent, source[Folders], target[Folders];
static FSSpec stage;
static char destination[256], status[160], detail[160];
static Transfer transfer;
static int active, checking, indexNow, forkNow, created, complete, problemFolder;
static LONGINT fileIDs[Files], remaining;
static unsigned long modified[Files];
static Digest digest;
static short input;

static int existingCopy(void)
{
    if (!parent.id) return 0;
    FSSpec final = childSpec(parent, PRODUCT);
    CInfoPBRec pb;
    return !fileInfo(&final, &pb) && is_directory(&pb);
}

static void controls(void)
{
    LabEnable(Choose, !active);
    LabEnable(Install, !active && parent.id && !existingCopy());
    LabEnable(Verify, !active && parent.id);
    LabEnable(Stop, active);
    LabEnable(Show, complete && !active);
    LabRefresh();
}

static void ready(void)
{
    complete = 0;
    if (existingCopy()) {
        strcpy(status, PRODUCT " is already here.");
        strcpy(detail, "Verify this copy or choose another location for a new one.");
    } else {
        strcpy(status, parent.id ? "Ready to install." : "Choose a destination first.");
        strcpy(detail, "Existing files will be left alone.");
    }
    controls();
}

static OSErr location(Folder folder)
{
    Str255 name;
    CInfoPBRec pb;
    OSErr e = catalog(folder.vol, folder.id, name, -1, &pb);
    if (e) return e;
    /* Selecting the installed folder should verify it, not propose another
       installation inside it. Use the catalog ID to honor HFS case folding. */
    if (folder.id != 2) {
        Folder enclosing = {folder.vol, pb.dirInfo.ioDrParID}, found;
        FSSpec candidate = childSpec(enclosing, PRODUCT);
        if (!openDirectory(&candidate, &found) && found.id == folder.id) {
            folder = enclosing;
            e = catalog(folder.vol, folder.id, name, -1, &pb);
            if (e) return e;
        }
    }
    memcpy(destination, name+1, name[0]);
    destination[name[0]] = 0;
    parent = folder;
    return noErr;
}

static OSErr directory(FSSpec file, Folder *dir, int make)
{
    LONGINT id;
    if (!make) return openDirectory(&file, dir);
    OSErr e = FSpDirCreate(&file, smSystemScript, &id);
    if (!e) *dir = (Folder){file.vRefNum, id};
    return e;
}

static OSErr tree(FSSpec root, Folder *dirs, int make, int installed)
{
    OSErr e = directory(root, dirs, make);
    if (e) problemFolder = 0;
    /* The managed package destination must exist on disk, even when empty.
       Its user-added contents are outside the installer manifest. */
    for (int i=1; !e && i<Folders; i++)
        if (installed || strcmp(folders[i], "Installed")) {
            e = directory(childSpec(dirs[0], folders[i]), dirs+i, make);
            if (e) problemFolder = i;
        }
    return e;
}

/* Finder can change the staging tree while we yield. Only unlink files and
   empty directories with the catalog IDs we created, never a replacement. */
static int removeOwned(FSSpec f, LONGINT id, int folder)
{
    CInfoPBRec pb;
    OSErr e = fileInfo(&f, &pb);
    if (e == fnfErr) return 0;
    if (e || !!is_directory(&pb) != folder ||
        (folder ? pb.dirInfo.ioDrDirID : pb.hFileInfo.ioDirID) != id) return 1;
    return FSpDelete(&f) != noErr;
}

static int discard(void)
{
    int left = 0;
    if (!created || !target[0].id) return 0;
    for (int i=0; i<Files; i++) {
        const Entry *p = plan+i;
        if (fileIDs[i])
            left |= removeOwned(childSpec(target[p->folder], p->name), fileIDs[i], 0);
    }
    for (int i=Folders-1; i>0; i--)
        if (target[i].id)
            left |= removeOwned(childSpec(target[0], folders[i]), target[i].id, 1);
    return left | removeOwned(stage, target[0].id, 1);
}

static void finish(OSErr e)
{
    closeRef(&input, e);
    if (transfer.active) finishTransfer(&transfer, e);
    active = 0;
    if (e) {
        int left = discard();
        if (e == userCanceledErr) strcpy(status, "Stopped.");
        else if (transfer.cleanup && created) strcpy(status, "Copy interrupted. Check the unfinished folder.");
        else if (e == dupFNErr) strcpy(status, PRODUCT " already exists. Nothing was replaced.");
        else if (checking && e == fnfErr) strcpy(status, "The installation is missing a folder or file.");
        else if (e == SourceChanged) strcpy(status, "The destination changed during setup. Check it and try again.");
        else if (e == wPrErr || e == vLckdErr) strcpy(status, "The destination is read-only.");
        else if (e == dskFulErr) strcpy(status, "There is not enough free space.");
        else if (e == BadDigest || e == Different) strcpy(status, "Verification failed. Check the original disc and try again.");
        else sprintf(status, "%s failed (Mac OS error %d).", checking ? "Verification" : "Installation", e);
        if (left) sprintf(detail, "Inspect the unfinished folder %.*s.", stage.name[0], stage.name+1);
        else if (e == dupFNErr) strcpy(detail, "Choose another folder or verify the existing copy.");
        else if (e == userCanceledErr) strcpy(detail, "You can start again when ready.");
        else if (problemFolder > 0)
            sprintf(detail, "Check the %s folder%s.", folders[problemFolder],
                    checking ? " in " PRODUCT : " and the destination");
        else if (e == BadDigest || e == Different)
            sprintf(detail, "%s does not match the original. Use a trusted disc.", plan[indexNow].name);
        else if (indexNow >= 0 && indexNow < Files)
            sprintf(detail, "Check the name and location of %s.", plan[indexNow].name);
        else strcpy(detail, checking ? "Choose the folder containing " PRODUCT "." : "Check the disc and choose a writable destination.");
    } else {
        complete = 1;
        sprintf(status, "%d applications %s.", APP_COUNT, checking ? "verified" : "installed and verified");
        strcpy(detail, "Choose Show in Finder to see the folder. No restart is needed.");
    }
    created = 0;
    controls();
}

static void begin(int verify)
{
    Folder disc;
    FSSpec final = childSpec(parent, PRODUCT);
    CInfoPBRec pb;
    checking = verify;
    indexNow = problemFolder = -1;
    complete = forkNow = created = 0;
    transfer.cleanup = 0;
    memset(fileIDs, 0, sizeof fileIDs);
    memset(target, 0, sizeof target);
    OSErr e;
    if (verify) e = tree(final, target, 0, 1);
    else {
        e = fileInfo(&final, &pb);
        if (e != fnfErr) { finish(e ? e : dupFNErr); return; }
        e = appFolder(&disc);
        if (!e) e = tree(childSpec(disc, "Applications"), source, 0, 0);
        if (!e) {
            char name[32];
            sprintf(name, "Sheep Setup %08lx", TickCount());
            stage = childSpec(parent, name);
            created = 1;
            e = tree(stage, target, 1, 1);
        }
    }
    if (e) { finish(e); return; }
    indexNow = 0;
    active = 1;
    strcpy(status, verify ? "Verifying files..." : "Installing and verifying files...");
    strcpy(detail, "Preparing...");
    controls();
}

static int matchesEntry(const HFileInfo *info, const Entry *p)
{
    return info->ioFlFndrInfo.fdType == p->type &&
        info->ioFlFndrInfo.fdCreator == p->creator &&
        (p->type != 'APPL' || (info->ioFlFndrInfo.fdFlags & 0x2000)) &&
        info->ioFlLgLen == p->size[0] && info->ioFlRLgLen == p->size[1];
}

/* Read the destination independently of Transfer's source comparison.
   A damaged disc must not validate itself just because both copies agree. */
static OSErr checkChunk(const Entry *p, FSSpec *file)
{
    static unsigned char block[16384];
    OSErr e = noErr;
    if (!input) {
        CInfoPBRec pb;
        e = fileInfo(file, &pb);
        if (e) return e;
        HFileInfo *info = &pb.hFileInfo;
        if (is_directory(&pb) || !matchesEntry(info, p)) return BadDigest;
        if (fileIDs[indexNow] && fileIDs[indexNow] != info->ioDirID) return SourceChanged;
        fileIDs[indexNow] = info->ioDirID;
        if (forkNow && modified[indexNow] != info->ioFlMdDat) return SourceChanged;
        modified[indexNow] = info->ioFlMdDat;
        remaining = p->size[forkNow];
        digestInit(&digest);
        if (remaining) {
            e = openFork(file, forkNow, fsRdPerm, &input);
            if (e) return e;
        }
    }
    if (remaining) {
        LONGINT n = remaining > (LONGINT)sizeof block ? (LONGINT)sizeof block : remaining;
        e = readExact(input, block, n);
        if (e) return e;
        digestAdd(&digest, block, n);
        remaining -= n;
        if (remaining) return noErr;
    }
    e = closeRef(&input, noErr);
    if (e) return e;
    unsigned char hash[32];
    char hex[65];
    digestEnd(&digest, hash);
    digestHex(hex, hash);
    if (strcmp(hex, p->hash[forkNow])) return BadDigest;
    if (++forkNow == 2) { forkNow = 0; indexNow++; LabRefresh(); }
    return noErr;
}

/* A directory ID survives a Finder move. Re-resolve every expected path
   after the last yield before reporting success or publishing the tree.
   IDs and timestamps catch ordinary edits, not changes with forged dates. */
static OSErr recheckPaths(FSSpec root)
{
    Folder live[Folders];
    OSErr e = tree(root, live, 0, 1);
    if (e) return e;
    for (int i=0; i<Folders; i++)
        if (live[i].id != target[i].id) { problemFolder = i; return SourceChanged; }
    for (int i=0; i<Files; i++) {
        const Entry *p = plan+i;
        FSSpec file = childSpec(live[p->folder], p->name);
        CInfoPBRec pb;
        e = fileInfo(&file, &pb);
        if (e) return e;
        HFileInfo *info = &pb.hFileInfo;
        if (is_directory(&pb) || info->ioDirID != fileIDs[i] ||
            info->ioFlMdDat != modified[i] || !matchesEntry(info, p)) return SourceChanged;
    }
    return noErr;
}

static unsigned idle(void)
{
    if (!active) return 20;
    if (indexNow == Files) {
        FSSpec final = childSpec(parent, PRODUCT);
        OSErr e = recheckPaths(checking ? final : stage);
        if (!checking && !e) e = FSpRename(&stage, final.name);
        finish(e);
        return 0;
    }
    const Entry *p = plan + indexNow;
    FSSpec file = childSpec(target[p->folder], p->name);
    OSErr e;
    if (!checking && !fileIDs[indexNow]) {
        if (!transfer.active) {
            sprintf(detail, "Copying %s", p->name);
            e = startTransfer(&transfer, childSpec(source[p->folder], p->name), target[p->folder], 1);
            if (e) { finish(e); return 0; }
            CInfoPBRec *pb = &transfer.original;
            if (pb->hFileInfo.ioFlLgLen != p->size[0] || pb->hFileInfo.ioFlRLgLen != p->size[1]) {
                finish(BadDigest); return 0;
            }
        }
        e = stepTransfer(&transfer);
        if (!e && !transfer.active) {
            CInfoPBRec pb;
            e = fileInfo(&file, &pb);
            if (!e) fileIDs[indexNow] = pb.hFileInfo.ioDirID;
        }
    } else {
        sprintf(detail, "Checking %s", p->name);
        e = checkChunk(p, &file);
    }
    if (e) finish(e);
    return 0;
}

static void command(int id)
{
    if (active) {
        if (id == Stop) finish(userCanceledErr);
        return;
    }
    if (id == Show && complete) {
        if (LabReveal(parent.vol, parent.id, PRODUCT)) {
            strcpy(detail, "Finder could not show the folder. Open it at the destination above.");
            LabRefresh();
        }
    } else if (id == Choose) {
        Folder dir;
        OSErr e = chooseFolder(&dir, "Choose a destination for " PRODUCT);
        if (e == userCanceledErr) return;
        if (!e) e = location(dir);
        if (e) {
            snprintf(detail, sizeof detail, "Folder unchanged. Could not select it (Mac OS error %d).", e);
            LabRefresh();
            return;
        }
        ready();
    } else if (parent.id && (id == Install || id == Verify)) begin(id == Verify);
}

static void key(int c)
{
    if (c == 27 && active) command(Stop);
}

static void draw(void)
{
    char line[320];
    unsigned long fg = LabText();
    boxFill(0,0,Width,Height,LabSurface());
    boxFill(0,0,Width,64,0x243b59);
    font(18,bold,paper); label(18,28,"Install Sheep Apps");
    sprintf(line, "%d applications, sample sounds and two practice packages", APP_COUNT);
    font(11,0,paper); label(19,49,line);
    font(10,bold,fg); label(18,89,"DESTINATION");
    boxFill(18,99,374,29,paper);
    font(12,0,ink);
    sprintf(line,"%s%s", destination, parent.id ? ":" PRODUCT : "Choose a folder");
    clipped(26,118,356,line);
    font(11,0,fg); label(18,151,"Install creates a new folder. Verify checks a copy you already have.");
    boxFill(18,167,496,16,shade);
    boxFill(19,168,494,14,paper);
    int progress = complete ? Files : active ? indexNow : 0;
    if (progress) boxFill(19,168,494*progress/Files,14,sea);
    font(12,bold,fg); clipped(18,207,496,status);
    font(11,0,fg); clipped(18,228,496,detail);
}

int main(void)
{
    static const LabItem menu[] = {{"Choose Folder...",'D',Choose},{"Install",'I',Install},
        {"Verify",'V',Verify},{"Show in Finder",'R',Show},{"Stop",'.',Stop},{"Quit",'Q',LabQuit},{NULL,0,0}};
    if (!LabBegin("Install Sheep Apps",Width,Height,menu) ||
        !LabButton(Choose,"Choose...",401,102,112) ||
        !LabButton(Stop,"Stop",18,262,92) ||
        !LabButton(Show,"Show in Finder",120,262,149) ||
        !LabButton(Verify,"Verify",282,262,105) ||
        !LabButton(Install,"Install",398,262,115)) return 1;
    short vol;
    LONGINT dir;
    if (!FindFolder(-32768, kSystemFolderType, false, &vol, &dir))
        location((Folder){vol,2});
    ready();
    LabRun((LabActions){draw, command, NULL, key, idle});
    /* LabRun has disposed the controls. Clean up without touching the window. */
    if (active) {
        closeRef(&input, userCanceledErr);
        if (transfer.active) finishTransfer(&transfer, userCanceledErr);
        discard();
    }
    return 0;
}
