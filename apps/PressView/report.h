#pragma once
#include "ClassicUI.h"
#include "ResourceView.h"
#include "Text.h"
#include "Button.h"
#include "TabBar.h"
#include "ColumnListView.h"
#include "GAColorRamp.h"
#include <cstring>
#include <cstdio>
#include "Manifest.h"
#include "PressReview.h"
#include <set>
#ifndef CLASSIC_PREVIEW
#include <Multiverse.h>
#include "LabSave.h"
#endif
using namespace ClassicUI;
struct Product {
    std::string name,category,build,path,summary,tip,change,finder;
    unsigned long color;
    const char* advice=nullptr;
    bool liked=false;
};
static std::vector<Product> items;
static std::string decimal(long v){char b[18];std::sprintf(b,"%ld",v);return b;}
static Product* lookup(const std::string& id){
    for(auto& e:items)if(e.path==id)return &e;
    return nullptr;
}
// Draw small app tiles using the same QuickDraw primitives in preview and on the Mac.
static void tile(const Rect& r,unsigned long rgb){
    RGBColor c={(unsigned short)((rgb>>16)*257),(unsigned short)(((rgb>>8)&255)*257),(unsigned short)((rgb&255)*257)};
    GA::ForeRGB(c);PaintRect(&r);
    ForeColor(blackColor);FrameRect(&r);
    int l=r.left,t=r.top,w=r.right-l;
    ForeColor(whiteColor);
    MoveTo(l+1,t+1);LineTo(l+w-2,t+1);MoveTo(l+1,t+1);LineTo(l+1,t+w-2);
    for(int y=4;y<w-3;y+=3){
        MoveTo(l+4,t+y);LineTo(l+w-4-(y==4?3:0),t+y);
    }
    ForeColor(blackColor);
}
struct Report {
    ViewPtr root;
    ColumnListViewImpl* all;
    ColumnListViewImpl* saved;
    TabBarView* tabs;
    int layout=2;
    Product* current=nullptr;
    struct Position { int row=0, offset=0; };
    std::vector<Position> positions;
    int page=0;
    bool restorePosition=false;
    std::string reportName;
    WindowPtr window=nullptr;
    bool canMove(int delta) const {
        return tabs->selectedIndex()!=1 && page+delta>=0 && page+delta<(int)positions.size();
    }
    void changePage(int target){
        if(target==page)return;
        positions[page].offset=all->scrollOffset();
        page=target;
        restorePosition=true;
    }
    TextView* text(const char* id){return FindView<TextView>(root,id,"Text");}
    ButtonView* button(const char* id){return FindView<ButtonView>(root,id,"Button");}
    void message(std::string s){ text("status")->setText(s); }
    void select(Product* p){
        current=p;
        std::string id=p?p->path:"";
        if(p && tabs->selectedIndex()!=1)
            positions[page].row=(p-items.data())%32;
        all->setSelectedRowId(id);
        saved->setSelectedRowId(p&&p->liked?id:"");
        text("detailTitle")->setText(p?p->name:"No item selected");
        text("purpose")->setText(p?p->summary:" ");
        text("build")->setText(p?p->finder:" ");
        text("path")->setText(p?p->path:" ");
        text("state")->setText(p?p->change+(p->advice?std::string("    ")+p->advice:""):" ");
        text("tip")->setText(p?p->tip:" ");
        text("selection")->setText(p?p->path:items.empty()?(!reportName.empty()?"Empty report":"No report open"):"No favorites yet");
        text("description")->setText(p?p->summary:items.empty()?(!reportName.empty()?"No entries in this report.":"Open a PressCheck report."):"Choose Browse and add a favorite.");
        button("fav")->setEnabled(p!=nullptr);
        button("fav")->setTitle(p&&p->liked?"Unfavorite":"Add Favorite");
    }
    void populate(){
        std::vector<ColumnListRow> rows,likes;
        // A favorite can be on a different page. Keep its identity when
        // entering Details and return to the correct page in Browse.
        if(current&&tabs->selectedIndex()!=1)changePage((current-items.data())/32);
        button("save")->setEnabled(canMove(-1));
        button("launch")->setEnabled(canMove(1));
        // File menu resource 129, Next Page and Previous Page.
        if(auto bar=getMenuBar()){
            bar->setItemEnabled(129,1,canMove(1));
            bar->setItemEnabled(129,4,canMove(-1));
        }
        for(auto& p:items){
            int index=&p-items.data();
            if(index/32!=page&&!p.liked)continue;
            ColumnListRow row;
            row.id=p.path;
            row.cells.push_back(CellContent::MakeText(p.name));
            if(layout>=1)row.cells.push_back(CellContent::MakeText(p.category));
            if(layout==2)row.cells.push_back(CellContent::MakeText(p.build));
            for(const char* s:{p.change.c_str(),p.liked?"Yes":"-"})
                row.cells.push_back(CellContent::MakeText(s));
            if(index/32==page)rows.push_back(row);
            if(p.liked){
                // Favorites bring same-named files from different pages together.
                row.cells[0]=CellContent::MakeText(p.path);
                likes.push_back(row);
            }
        }
        all->setRows(rows); saved->setRows(likes);
        if(!positions.empty() && restorePosition){
            all->restoreScroll(positions[page].offset);
            restorePosition=false;
        }
        text("count")->setText(items.empty()?"No report rows":tabs->selectedIndex()==1?
            decimal(likes.size())+(likes.size()==1?" favorite":" favorites"):decimal(items.size())+" items    Page "+decimal(page+1)+" of "+decimal((items.size()+31)/32));
        if(tabs->selectedIndex()==1 && (!current||!current->liked))
            current=likes.empty()?nullptr:lookup(likes[0].id);
        else if(tabs->selectedIndex()!=1&&!items.empty()&&(!current||(current-items.data())/32!=page))current=&items[page*32+positions[page].row];
        select(current);
    }
    void showSelection(){
        if(!current)return;
        // A review jump or favorite may point outside the remembered viewport.
        if(tabs->selectedIndex()==0)all->revealRow((current-items.data())%32);
        if(tabs->selectedIndex()==1){
            int row=0;
            for(auto& p:items){
                if(&p==current)break;
                if(p.liked)++row;
            }
            saved->revealRow(row);
        }
    }
    void chooseRow(Product* row){
        select(row);
        showSelection();
        message(row&&row->advice?row->advice:"Command-J for next change or risk.");
    }
    void nextReview(){
        // Details always shows the destination, even offscreen on another page.
        size_t start=current?current-items.data()+1:0;
        for(size_t j=0;j<items.size();j++){
            auto& row=items[(start+j)%items.size()];
            if(!row.advice)continue;
            current=&row;
            tabs->selectTab(2);
            populate();
            message("Command-J for next change or risk.");
            return;
        }
        message(reportName.empty()?"Open a report first.":"No changes or alias risks.");
    }
    void openFailed(std::string reason){
        if(!reportName.empty())reason+=" Still viewing "+reportName+".";
        message(reason);
    }
    void rescan(){
        FSSpec f{};short ref;LONGINT len=0;
        NavDialogOptions opts{};LabReply rep{};GrafPtr port;
        if(NavGetDefaultDialogOptions(&opts)){message("Cannot load file dialog.");return;}
        opts.dialogOptionFlags&=~kNavAllowMultipleFiles;
        LabPString(opts.windowTitle,"Open a PressCheck report");
        GetPort(&port);
        OSErr choice=NavGetFile(nullptr,&rep.api,&opts,nullptr,nullptr,nullptr,nullptr,nullptr);
        SetPort(port);
        if(choice)return;
        choice=rep.api.validRecord?LabSelection(&rep,&f):userCanceledErr;
        NavDisposeReply(&rep.api);
        if(choice)return;
        if(FSpOpenDF(&f,fsRdPerm,&ref)){openFailed("Cannot open report.");return;}
        OSErr e=GetEOF(ref,&len);
        if(e||len<1||len>1000000){FSClose(ref);openFailed("Report must fit 1 MB.");return;}
        std::string data(len,0);
        LONGINT n=len;e=FSRead(ref,&n,&data[0]);FSClose(ref);
        if(e||n!=len||!reportHeader(data)){openFailed("Cannot read report.");return;}
        std::vector<Product> next;
        std::set<std::string> paths;
        int reviews=0;
        size_t pos=data.find('\r');
        while(pos!=std::string::npos && pos+1<data.size()){
            size_t end=data.find('\r',pos+1);
            std::string line=data.substr(pos+1,end-pos-1),v[9];pos=end;
            size_t start=0;
            for(int i=0;i<9;i++){
                auto sep=line.find('\t',start);
                if((i<8)==(sep==std::string::npos)){openFailed("Invalid columns.");return;}
                v[i]=line.substr(start,sep-start);start=sep+1;
            }
            if(next.size()>=4096||!reportRow(v)){openFailed("Invalid row or too many entries.");return;}
            if(!paths.insert(v[0]).second){openFailed("Duplicate report path.");return;}
            Product r;
            r.path=v[0];r.name=v[0].substr(v[0].rfind(':')+1);
            r.category=v[3];r.build=v[4];r.summary=(v[2]=="Removed"?"Baseline only   ":"")+v[1]+"   "+v[3]+" data + "+v[4]+" resource bytes";
            r.change=v[2];r.tip=v[1]=="Folder"?"No file forks":v[7].substr(0,12)+" / "+v[8].substr(0,12);
            r.finder=v[1]=="Folder"?"-":v[5]+" / "+v[6]+"   (hex)";
            r.advice=pressAdvice(v[1].c_str(),v[2].c_str());
            if(r.advice)reviews++;
            r.color=v[2]=="Removed"?0x983f33:v[1]=="Folder"?0xc49b4d:v[1]!="File"?0xa8583c:
                    v[2]=="Original"||v[2]=="Same"?0x476988:0x457568;
            next.push_back(r);
        }
        // Commit title and navigation only after every row passed validation.
        current=nullptr;page=0;items.swap(next);
        reportName.assign((const char*)f.name+1,f.name[0]);
        positions.assign((items.size()+31)/32,Position{});
        restorePosition=true;
        saved->restoreScroll(0);
        std::string title="PressView - "+reportName;
        Str255 name;
        LabPString(name,title.c_str());
        SetWTitle(window,name);
        text("subtitle")->setText(decimal(reviews)+" to review");
        tabs->selectTab(0);populate(); message("Command-J for next change or risk.");
    }
    void move(int delta){
        if(!canMove(delta))return;
        changePage(page+delta);
        current=nullptr;
        tabs->selectTab(0);
        populate();
        message("Showing page "+decimal(page+1));
    }
    bool attach(ViewPtr v){
        root=v;root->backgroundColor(0xdddddd);
        tabs=FindView<TabBarView>(root,"tabs","TabBar");
        all=FindView<ColumnListViewImpl>(root,"all","ColumnListView");
        saved=FindView<ColumnListViewImpl>(root,"liked","ColumnListView");
        auto header=FindView<HStackView>(root,"toolbar","HStack");
        if(!header||!tabs||!all||!saved)return false;
        header->backdrop([](const Rect &r){
            Rect icon={(short)(r.top+1),r.left,(short)(r.top+27),(short)(r.left+26)};
#ifndef CLASSIC_PREVIEW
            Rect badge={(short)(r.top-2),(short)(r.left-2),(short)(r.top+30),(short)(r.left+30)};
            if(PlotIconID(&badge,0,0,128))
#endif
                tile(icon,0x476988);
            GA::SetForeColor(GA::kGray7);
            MoveTo(r.left-14,r.bottom+4);LineTo(r.right+13,r.bottom+4);
            ForeColor(whiteColor);
            MoveTo(r.left-14,r.bottom+5);LineTo(r.right+13,r.bottom+5);
            ForeColor(blackColor);
        });
        for(auto id:{"title","selection","detailTitle"})text(id)->color(0x293f79);
        text("subtitle")->color(0x555555);
        text("status")->color(0x315e4f);
        for(auto list:{all,saved}){
            list->font(3,12);
            list->drawsRowIcons([](const std::string& id,const Rect& rect,bool){
                if(auto p=lookup(id))tile(rect,p->color);
            });
            list->onSelection([this](std::string id){
                chooseRow(lookup(id));
            });
        }
        tabs->setOnTabChange([this](int tab,const std::string&){
            populate();
            showSelection();
            message(tab==1?"Favorites clear on opening a report or quitting.":"Command-J for next change or risk.");
        });
        button("fav")->setAction([this](){
            if(!current)return;
            current->liked=!current->liked;
            bool liked=current->liked;
            if(!liked && tabs->selectedIndex()==1){
                // Keep the next favorite at the deletion point, or the preceding
                // one at the end. Never leave a hidden target for a second click.
                Product* neighbor=nullptr;
                for(auto& row:items){
                    if(!row.liked)continue;
                    neighbor=&row;
                    if(neighbor>current)break;
                }
                current=neighbor;
            }
            populate();
            showSelection();
            message(liked?"Added to session favorites":"Removed from favorites");
        });
        button("refresh")->setAction([this](){rescan();});
        button("launch")->setAction([this](){move(1);});
        button("save")->setAction([this](){move(-1);});
        message("Choose Open to inspect a PressCheck report.");
        return true;
    }
};
