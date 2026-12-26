#pragma once
#include "LabKit.h"
enum { ManualFirst=41, ManualLast=46, ManualRefresh=47, ManualDepot=48 };
int manualSetup(void);
void manualEnter(void);
int manualBusy(void);
void manualClose(void);
LabActions manualActions(void);
int manualReviewPage(void);
void manualInstallMenu(int enabled);
