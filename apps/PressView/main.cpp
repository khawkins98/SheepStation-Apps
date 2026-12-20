#include "report.h"

#ifdef CLASSICUI_NATIVE_BUTTONS
// Multiversal omits these non-Carbon entry points in AppearanceLib.
extern "C" pascal LONGINT RegisterAppearanceClient(void);
extern "C" pascal LONGINT UnregisterAppearanceClient(void);
struct AppearanceSession {
    const bool ready=RegisterAppearanceClient()==0;
    ~AppearanceSession(){ if(ready) UnregisterAppearanceClient(); }
};
#else
struct AppearanceSession { const bool ready=false; };
#endif

int main() {
    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(nullptr);
    InitCursor();

    // Register before the window exists and unregister after all controls die.
    AppearanceSession appearance;
    auto content = LoadViewFromResource(128);
    if (!content) return 1;
    Report report;
    if (!report.attach(content)) return 2;
    bool quitRequested = false;
    bool requestNative=appearance.ready;
    auto selectBackend=[&](){
        int actual=0;
        for(auto id:{"refresh","save","fav","launch"}){
            auto button=report.button(id);
            button->useNativeButton(requestNative);
            actual+=button->hasNativeButton();
        }
        // Report actual handles. A failed NewControl cannot look like success.
        return requestNative ?
            "Appearance  "+decimal(actual)+"/4" : std::string("ClassicUI buttons");
    };
    WindowInfo info = LoadWindowInfoFromResource(128);
    ClassicWindow window(info.title, info.width, info.height, content);
    report.window=window.nativeWindow();
    selectBackend();
    if(!appearance.ready) report.message("Appearance unavailable. Using ClassicUI.");
    auto menuBar = MenuBarFromResource(128, 128, {
        {"quit", [&]() { quitRequested = true; }},
        {"review",[&](){report.nextReview();window.invalidate();}},
        {"open",[&](){report.move(1);window.invalidate();}},
        {"export",[&](){report.move(-1);window.invalidate();}},
        {"rescan", [&]() {report.rescan();window.invalidate();}},
        {"toggle",[&](){
            requestNative=appearance.ready && !requestNative;
            report.message(selectBackend());
            window.invalidate();
        }}
    });
    window.unhandledArrow=[&](char key) {
        int page=report.tabs->selectedIndex();
        if (key<30) {
            int target=page+(key==28?-1:1);
            if(target>=0&&target<3) {
                report.tabs->selectTab(target);
                report.populate();
            }
            return true;
        }
        if(page==2||!report.current)return false;
        int n=(int)(report.current-items.data()),step=key==30?-1:1;
        for(int i=n+step;i>=0&&i<(int)(items.size());i+=step) {
            if((page==0&&i/32==report.page)||(page==1&&items[i].liked)) {
                report.select(&items[i]);
                report.showSelection();
                break;
            }
        }
        return true;
    };
    int last=-1;
    do {
        int layout=window.width()<480?0:window.width()<600?1:2;
        if(last==layout)continue;
        last=layout;
        // Omit hidden cells as zero-width text can draw into its neighbor. The repeated build field yields space first.
        std::vector<ListColumn> cols;
        cols.emplace_back("name","Document",162,AlignLeft);
        cols[0].flexGrow=1;
        if(layout>=1)cols.emplace_back("category","Data",layout==2&&window.width()<635?88:112,AlignLeft);
        if(layout==2)cols.emplace_back("build","Resource",window.width()<635?92:112,AlignLeft);
        cols.emplace_back("state","Change",90,AlignLeft);
        cols.emplace_back("liked","Favorite",68,AlignLeft);
        report.all->setColumns(cols);
        report.saved->setColumns(cols);
        report.layout=layout;
        report.populate();
        report.text("subtitle")->setHidden(layout==0);
        window.rebuildContent();
        window.invalidate();
    } while(!quitRequested&&window.processEvent());
    setMenuBar(nullptr);
    return 0;
}
