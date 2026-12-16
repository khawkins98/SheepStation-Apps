#pragma once
#include "PanelPrefs.h"

enum { Home=20, UpdateNow, Automatic, Schedule, Download, Ask,
       EachMinute, Daily, Weekly, Done };
static int panel=1,scheduling;

static int panelControls(void){
    return LabButton(UpdateNow,"Update Now",119,92,131)&&
           LabCheck(Automatic,"Check for updates automatically",25,151,318)&&
           LabButton(Schedule,"Set Schedule\311",205,181,137)&&
           LabCheck(Download,"Download updates automatically",25,282,318)&&
           LabCheck(Ask,"Ask me to confirm before installing",25,331,318)&&
           LabButton(EachMinute,"Every Minute",107,177,155)&&
           LabButton(Daily,"Every Day",107,211,155)&&
           LabButton(Weekly,"Every Week",107,245,155)&&
           LabButton(Done,"Done",245,366,109);
}
static void panelRefresh(void){
    for(int id=UpdateNow;id<=Done;id++){
        int show=panel&&(scheduling==(id>=EachMinute));
        LabVisible(id,show);
        LabEnable(id,show&&id!=Download);
    }
    LabSet(Automatic,prefs.automatic);
    LabSet(Ask,prefs.ask);
}
static void panelCommand(int id){
    PanelPrefs p=prefs;
    if(id==Schedule)scheduling=1;
    else if(id==Done)scheduling=0;
    else if(id==Ask){p.ask=!p.ask;savePrefs(p);}
    else if(id==Automatic){
        p.automatic=!p.automatic;
        p.origin=p.automatic?panelTime():0;
        savePrefs(p);
    }else if(id>=EachMinute&&id<=Weekly){
        p.seconds=id==EachMinute?Minute:id==Daily?Day:Week;
        if(p.seconds!=prefs.seconds){
            if(p.automatic)p.origin=panelTime();
            savePrefs(p);
        }
    }
}
static void centered(int y,const char *s){
    label((W-TextWidth((Ptr)s,0,strlen(s)))/2,y,s);
}
static void panelGroup(int top,int bottom,const char *title){
    unsigned long bg=LabSurface();
    bevel(12,top,W-24,bottom-top,bg,1);
    font(12,bold,LabText());
    boxFill(22,top-8,TextWidth((Ptr)title,0,strlen(title))+10,17,bg);
    /* boxFill leaves QuickDraw's foreground set to the panel color. */
    font(12,bold,LabText());
    label(27,top+4,title);
}
static void paintHome(void){
    Rect icon;
    unsigned long fg=LabText();
    const char *interval=prefs.seconds==Day?"Every day":prefs.seconds==Week?"Every week":"Every minute";
    SetRect(&icon,168,12,200,44);
    PlotIconID(&icon,0,0,129);
    font(14,bold,fg);centered(64,scheduling?"Set Schedule":"Software Update");
    font(11,0,fg);
    if(scheduling){
        centered(83,"Choose how often to check the Packages folder.");
        panelGroup(112,294,"Check for updates");
        font(12,bold,fg);centered(148,interval);
        font(11,0,fg);
        centered(318,"Changes take effect immediately.");
        centered(336,prefs.automatic?"Changing the interval restarts the schedule.":
                 "Turn on automatic checking in Software Update.");
        if(notice){font(10,0,fg);centered(357,notice);}
        return;
    }
    centered(81,"Check the Packages folder for new software.");
    panelGroup(139,248,"Schedule");
    font(12,0,fg);label(46,197,interval);
    font(11,0,fg);
    label(26,222,"Checks while open and when overdue at launch.");
    label(26,238,"The schedule restarts after each check.");
    panelGroup(268,365,"Downloads and Installation");
    font(11,0,fg);label(46,319,"Local packages only. You choose what to install.");
    font(10,0,fg);
    centered(388,notice?notice:prefs.automatic?"Automatic checking is on.":"Automatic checking is off.");
}
