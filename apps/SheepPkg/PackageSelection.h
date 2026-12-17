#pragma once

typedef struct { int row; char digest[65]; } PackageSelection;

/* Re-entering Advanced rescans the folder. Even the same row number may
   now identify a different file, so discard the old readout on every reset. */
static void selectPackage(PackageSelection *s,int row){
 s->row=row;
 s->digest[0]=0;
}
