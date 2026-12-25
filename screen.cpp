#include "panel.h"
#include "live.h"
#include "worldpanel.h"
#include "monitor.h"
#include "wsprkey.h"
#include <cassert>
#include <QThread>
namespace wspr {
struct MonitorTest {
    static void run(){
        DisplayTimer front,ext;
        assert(front.current("WSPR",5)=="K4" && !front.due(299999) && front.due(300000));
        assert(ext.current("WorldView",0)=="WorldView");
        assert(ext.current("WorldView",1)=="K4" && ext.due(60000) && !front.due(60000));
        assert(front.current("K4",5)=="K4" && !front.due(3600000));
        QWidget window(nullptr,Qt::FramelessWindowHint),branch(&window),pane(&branch);
        window.setGeometry(1024,0,1280,720);
        window.show();qApp->processEvents();
        MonitorController c(nullptr);
        c.tick.stop();
        c.bounds=[](){return QRect(1024,0,1280,720);};
        c.isPane=[&](QWidget *w){return w==&pane;};
        c.mode="K4";c.apply();assert(!c.view && pane.isVisible());
        c.mode="WSPR";c.apply();assert(c.grid && !pane.isVisible());
        QJsonArray sample{"","1420",-17,.2,14.097116,0,"JA1ABC","PM95",30};
        c.grid->receive({{"grid","FN42"},{"history",QJsonArray{sample}}});
        assert(c.grid->history.size()==1 && decodeCell(sample,3,"FN42")=="14.097116");
        assert(decodeCell(sample,5,"FN42")=="JA1ABC" && decodeCell(sample,8,"FN42").toInt()>9000);
        c.grid->receive({{"history",QJsonArray{}}});
        assert(c.grid->history.isEmpty());
        c.mode="WorldView";c.apply();assert(c.view && !c.grid && !pane.isVisible());
        auto cached=c.mapView.data();
        c.mode="K4";c.apply();assert(pane.isVisible() && !c.view);
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        assert(c.mapView && !c.mapView->isVisible() && cached->panel->isHidden());
        c.mode="WorldView";c.apply();assert(c.view==cached && !cached->panel->isHidden());
        c.mode="K4";c.apply();assert(pane.isVisible() && !c.view);
        c.mode="WSPR";c.apply();assert(c.grid);
        window.move(0,0);qApp->processEvents();assert(!c.view->isVisible());
        c.apply();assert(!c.view && pane.isVisible());
        window.move(1024,0);qApp->processEvents();c.apply();assert(c.grid);
        c.bounds=[](){return QRect();};c.apply();assert(!c.view && pane.isVisible());
    }
};
}
static void check(QWidget &panel, QString name,bool hdmi=false) {
    qApp->processEvents();
    QRect safe=hdmi?panel.rect():QRect(22,36,980,540);
    for(auto w:panel.findChildren<QWidget*>()) {
        if (!w->isVisible() || w->size()==panel.size()) continue;
        auto box=QRect(w->mapTo(&panel,QPoint()),w->size());
        if(!safe.contains(box)) qFatal("Unsafe %s at %d,%d size %dx%d",qPrintable(w->objectName()),box.x(),box.y(),box.width(),box.height());
        auto l=qobject_cast<QLabel*>(w);
        auto b=qobject_cast<QAbstractButton*>(w);
        auto s=l?l->text():b?b->text():QString();
        if(s.contains('\n')){
            auto parts=s.split('\n');
            assert(w->fontMetrics().height()*parts.size()<=w->height());
            for(auto part:parts)assert(w->fontMetrics().horizontalAdvance(part)<=w->width());
            continue;
        }
        if(s.isEmpty())continue;
        if(l && l->wordWrap()){
            assert(l->heightForWidth(l->width())<=l->height());
            continue;
        }
        int extra=qobject_cast<QCheckBox*>(w)?34:0;
        if(w->fontMetrics().horizontalAdvance(s)+extra>w->width() || w->fontMetrics().height()>w->height())
            qFatal("Text overflow: %s",qPrintable(s));
    }
    assert(panel.grab().save(name+".png"));
}
namespace wspr {
struct IdleTest {
    static void checkDraft(const WorldPanel &panel){
        auto show=panel.draft.value("externalShow").toObject();
        assert(show.size()==7 && !show.contains("events") && !show.contains("choose"));
        assert(show["mode"]=="Adaptive" && show["band"]=="20");
    }
    static void run(QWidget *parent,QJsonObject event){
        IdleAtlas player(parent,true);
        auto t=QDateTime::currentSecsSinceEpoch();
        QJsonObject options{{"mode","Rotate"},{"maps",QJsonArray{"WSPR","Paths","Aurora","Absorption","Greyline"}},
            {"seconds",15},{"band","20"},{"overlay",true},{"skip",true},{"triggers",QJsonArray{"Storm"}}};
        QJsonObject cfg{{"externalShow",options},{"externalFull",true},{"externalIdle",5},{"rings",true}};
        event["settings"]=cfg;
        event["grid"]="FN42";event["stationGrid"]="FN42";event["call"]="K1ABC";
        QJsonObject spot{{"epoch",double(t-40)},{"freq",14097122},{"tx_sign","JA1ABC"},{"tx_loc","PM95"},
            {"rx_sign","K1ABC"},{"rx_loc","FN42"}};
        event["paths"]=QJsonArray{spot};event["openPaths"]=QJsonArray{spot};
        event["routes"]=QJsonArray{QJsonArray{10,50,6000,2,22,60,"Germany",0,0,45,1.0},
            QJsonArray{150,-30,16500,6,16,263,"Australia",0,0,40,1.0},
            QJsonArray{19,-25,12500,5,20,120,"Namibia",150,0,60,.6}};
        auto data=event["feeds"].toObject();
        data["model"]=QJsonObject{{"epoch",double(t)}};
        data["aurora"]=QJsonObject{{"epoch",double(t-5500)},{"cells",QJsonArray{QJsonArray{50}}}};
        data["drap"]=QJsonObject{{"epoch",double(t)},{"cells",QJsonArray{QJsonArray{100}}}};
        event["feeds"]=data;
        player.start();player.sync(event,t,true);assert(player.view()=="WSPR");
        player.sync(event,t+15,false);assert(player.view()=="Paths");
        assert(player.map->predictions.size()==3 && player.map->combine);
        assert(player.map->predictions[0].color==QColor("#53ed9b"));
        check(player,"idle-paths",true);
        assert(QMetaObject::invokeMethod(&player.fade,"timeout",Qt::DirectConnection));
        assert(player.next->isHidden() && player.alerts->isHidden());
        player.motion();
        assert(!player.next->isHidden() && !player.alerts->isHidden());
        auto frame=player.map->grab().toImage().convertToFormat(QImage::Format_RGB32);
        int filled=0;
        for(int y=0;y<frame.height();y++)for(int x=0;x<frame.width();x++)
            if(frame.pixel(x,y)==player.map->predictions.last().color.rgb())++filled;
        assert(filled<5000);
        player.map->advance(0);player.sync(event,t+40,true);assert(player.paused && player.view()=="Paths");
        player.map->advance(0);player.sync(event,t+55,false);assert(player.view()=="Absorption");
        assert(player.map->overlay.pixelColor(0,0).alpha()>0);
        data["drap"]=QJsonObject{{"epoch",double(t)},{"cells",QJsonArray{QJsonArray{0}}}};
        event["feeds"]=data;player.sync(event,t+55,true);
        assert(player.legend->text().contains("No affected frequencies"));
        player.map->weatherGrid(QJsonArray{QJsonArray{0,4,9,50,100}},true);
        assert(player.map->overlay.pixelColor(2,0).alpha()<6 && player.map->overlay.pixelColor(4,0).alpha()>180);
        player.map->advance(-1);assert(player.view()=="Paths");
        player.map->advance(1);player.map->advance(1);assert(player.view()=="Greyline");
        options["mode"]="Adaptive";options["maps"]=QJsonArray{"Openings"};
        cfg["externalShow"]=options;event["settings"]=cfg;
        data["solar"]=QJsonObject{{"kp",QJsonArray{QJsonArray{double(t),6}}}};
        data["aurora"]=QJsonObject{{"epoch",double(t)},{"cells",QJsonArray{QJsonArray{50}}}};
        event["feeds"]=data;
        player.sync(event,t+56,true);assert(player.view()=="Aurora");
        player.sync(event,t+71,true);assert(player.view()=="Openings");
        player.sync(event,t+72,true);assert(player.view()=="Openings" && player.map->reports.paths.size()==1);
        options["mode"]="Fixed";options["maps"]=QJsonArray{"Greyline"};options["band"]="Rotate";
        cfg["externalShow"]=options;event["settings"]=cfg;
        player.sync(event,t+73,true);assert(player.band()=="160");
        player.sync(event,t+88,false);assert(player.band()=="80");
        cfg["remember"]=true;event["settings"]=cfg;
        event["position"]=QJsonArray{1,-.7839377572016459,0};
        player.start();player.sync(event,t+89,true);
        assert(player.map->view()==event["position"].toArray());
        player.map->zoom(1.5);
        auto adjusted=player.map->view();
        player.sync(event,t+105,true);assert(player.map->view()==adjusted);
        event["position"]=QJsonArray{2,-.75,-.25};
        player.sync(event,t+106,true);assert(player.map->view()==event["position"].toArray());
        cfg["remember"]=false;event["settings"]=cfg;
        player.sync(event,t+107,true);assert(player.map->view()==QJsonArray({1,0,0}));
        options["maps"]=QJsonArray{"MUF"};options["band"]="20";
        cfg["externalShow"]=options;event["settings"]=cfg;
        QJsonArray sectors,profile;
        for(int j=0;j<13;j++)profile.append(10.);
        for(int j=0;j<24;j++)sectors.append(profile);
        data["model"]=QJsonObject{{"epoch",double(t)},{"sectors",sectors}};
        event["feeds"]=data;player.sync(event,t+108,true);
        assert(player.legend->text().contains("No F2 return"));
    }
};
}
int main(int argc,char **argv) {
    assert(qgetenv("QT_QPA_PLATFORM")=="offscreen");
    QApplication app(argc,argv);
    wspr::MonitorTest::run();
    {
        wspr::Graph plot(nullptr);
        QJsonArray spectrum;
        for(int i=0;i<960;++i)spectrum.append(qMax(0,160-qAbs(i-240)*30));
        plot.push(spectrum);
        auto first=plot.grab().toImage();
        assert(first.size()==QSize(960,93));
        // The 1450 Hz peak straddles the grid at x=239. Neighbouring LCD
        // pixels must show the slope, not one repeated five-pixel block.
        for(int x=240;x<244;++x)
            assert(first.pixel(x,23)!=first.pixel(x+1,23));
        spectrum[240]=0;
        plot.push(spectrum);
        auto second=plot.grab().toImage();
        for(int x=0;x<960;++x)assert(first.pixel(x,23)==second.pixel(x,24));
        assert(first.pixel(240,23)!=second.pixel(240,23));
        QFile sample("waterfall.json");
        if(sample.open(QIODevice::ReadOnly)){
            wspr::Graph replay(nullptr);
            replay.tone=1555;
            for(auto row:QJsonDocument::fromJson(sample.readAll()).array()) replay.push(row.toArray());
            assert(replay.grab().save("spectrum-replay.png"));
        }
        QFile captured("live-rows.json");
        if(captured.open(QIODevice::ReadOnly)){
            wspr::Graph replay(nullptr);replay.setStyleSheet("background:black");replay.tone=1555;
            for(auto row:QJsonDocument::fromJson(captured.readAll()).array())replay.push(row.toArray());
            assert(replay.grab().save("waterfall-final.png"));
        }
    }
    // Match the physical Fn tray. A plain QPushButton inherits a larger gray label.
    QPushButton key;
    key.setStyleSheet("color: #dddddd; background: #333333; border: none;");
    QFont generic("DejaVu Sans");
    generic.setPixelSize(24);
    generic.setBold(true);
    key.setFont(generic);
    QFont action = generic;
    action.setPixelSize(18);
    key.setProperty("actionFont",action);
    key.setProperty("actionColor",QColor(Qt::white));
    {
        QWidget tray;tray.resize(1024,600);
        wspr::WsprKey button(&key,&tray);
        button.setGeometry(520,449,113,58);
        button.attachWorld(&tray,&tray,&key,4,QFileInfo("libk4world.so").absoluteFilePath());
        assert(button.world);
        int taps=0,holds=0;
        button.openWspr=[&]{++taps;};
        QObject::connect(button.world.data(),&QPushButton::clicked,[&]{++holds;});
        tray.show();app.processEvents();
        assert(!button.world->isVisible());
        button.click();assert(taps==1 && !holds);
        button.animateClick(800);
        QTimer::singleShot(1050,&app,&QApplication::quit);app.exec();
        auto atlas=tray.findChild<QWidget*>("WorldView");
        assert(atlas && atlas->isVisible() && taps==1 && holds==1);
        atlas->hide();
        button.click();assert(taps==2 && holds==1);
        for(int width:{113,148}){
            button.resize(width,58);
            auto face=button.grab().toImage();
            assert(face.save(QString("combined-fn-%1.png").arg(width)));
            QRect top,bottom;
            for(int y=0;y<58;++y)for(int x=0;x<width;++x){
                auto c=face.pixelColor(x,y);
                if(c.red()<230)continue;
                if(c.blue()>230)top|=QRect(x,y,1,1);
                if(c.blue()<90 && c.green()>195)bottom|=QRect(x,y,1,1);
            }
            assert(!top.isEmpty() && !bottom.isEmpty() && top.bottom()<bottom.top());
            assert(button.rect().adjusted(2,1,-2,-1).contains(top.united(bottom)));
        }
        button.move(870,457);app.processEvents();
        assert(QRect(22,36,980,540).contains(button.geometry()));
    }
    wspr::Panel panel(nullptr);
    panel.show();
    auto click=[&](QString s){
        for(auto b:panel.findChildren<QPushButton*>())
            if (b->isVisible() && b->text()==s) {b->click();return;}
        qFatal("Missing %s",qPrintable(s));
    };
    panel.display(QJsonDocument::fromJson(QFile::exists("result.json") ? []{
        QFile f("result.json"); f.open(QIODevice::ReadOnly); return f.readAll();
    }() : QByteArray("{}"))["history"].toArray());
    check(panel,"wspr");
    QFile reports(qgetenv("K4_WSPR_REPORTS"));
    assert(reports.open(QIODevice::WriteOnly));
    reports.write(R"([
        {"tx_sign":"JA1ABC","tx_loc":"PM95","rx_sign":"K1ABC","rx_loc":"FN42","epoch":1797661200,"freq":14097116,"snr":-17,"power":30},
        {"tx_sign":"K1ABC","tx_loc":"FN42","rx_sign":"VK2XYZ","rx_loc":"QF56"},
        {"tx_sign":"K1ABC","tx_loc":"FN42","rx_sign":"G4ABC","rx_loc":"IO91"},
        {"tx_sign":"PY2ABC","tx_loc":"GG66","rx_sign":"K1ABC","rx_loc":"FN42"},
        {"tx_sign":"K1ABC","tx_loc":"FN42","rx_sign":"K1ZZZ","rx_loc":"ZZ99"},
        {"tx_sign":"K1ABC","tx_loc":"CN87","rx_sign":"K1ZZZ","rx_loc":"FN31"},
        {"tx_sign":"K2ABC","tx_loc":"FN22","rx_sign":"K1ZZZ","rx_loc":"FN31"}
    ])");
    reports.close();
    click("Map");
    check(panel,"map");
    auto map=panel.findChild<QWidget*>("spotMap");
    assert(map);
    auto &paths=static_cast<wspr::SpotMap*>(map)->reports.paths;
    assert(paths.size()==4 && !paths[0].tx && paths[1].tx);
    click("Back");
    click("K1ABC");
    for(auto ch:QString("WA1XYZ")) click(ch);
    check(panel,"keyboard");
    click("Apply");
    click("FN42"); click("C"); click("Cancel");
    click("20 m"); click("37 dBm"); click("1500 Hz");
    check(panel,"settings");
    click("Map");
    assert(paths.isEmpty());
    check(panel,"empty");
    click("Back");
    click("WA1XYZ"); click("Cancel"); click("Back");
    assert(!panel.isVisible());
    assert(reports.open(QIODevice::ReadOnly));
    QJsonObject cfg{{"call","K1ABC"},{"grid","FN42"},{"power",37},{"pct",20},{"hz",1500},
        {"idle",0},{"hop",false},{"balanced",true},{"bands",QJsonArray{"20"}},{"psk",true},{"wsprnet",true},
        {"lookup",true},{"solar",true},{"band","20"},{"dawn",QJsonArray{"20","40"}},
        {"dusk",QJsonArray{"20","40"}},{"night",QJsonArray{"40"}},{"rxonly",QJsonArray{"6"}}};
    QJsonObject state{{"config",cfg},{"band","20"},{"dial",14095600},{"status","Stopped"},
        {"dials",QJsonObject{{"160",1836600},{"80",3568600},{"40",7038600},{"30",10138700},
            {"20",14095600},{"17",18104600},{"15",21094600},{"12",24924600},{"10",28124600},{"6",50293000}}},
        {"weather",QJsonArray{"154","8","2"}},{"paths",QJsonDocument::fromJson(reports.readAll()).array()},
        {"net",QJsonObject{{"lookup","ok"},{"wsprnet","sent"},{"psk","sent"}}},
        {"history",QJsonArray{QJsonArray{"","1420",-17,.2,14.097116,0,"JA1ABC","PM95",30},
                             QJsonArray{"","1420",-23,-.1,14.097051,1,"PY2ABC","GG66",37}}}};
    QWidget host;
    host.resize(1024,600);
    host.show();
    wspr::Live live(&host,true);wspr::WorldPanel world(&host,true);
    for(QWidget *appWindow:QList<QWidget*>{&live,&world}) {
        assert(appWindow->isWindow() && appWindow->windowType()==Qt::Tool);
        assert(appWindow->windowFlags().testFlag(Qt::FramelessWindowHint));
    }
    live.present();live.ingest(state);
    QFile waterfall("waterfall.json");
    if(waterfall.open(QIODevice::ReadOnly)){
        int seq=0;
        for(auto v:QJsonDocument::fromJson(waterfall.readAll()).array()){
            state["levels"]=v;
            state["serial"]=++seq;
            live.ingest(state);
        }
    }
    auto press=[&](QString s){
        for(auto b:live.findChildren<QPushButton*>()) if(b->isVisible() && b->text()==s){b->click();return;}
        qFatal("No button %s",qPrintable(s));
    };
    check(live,"operating");
    press("37 dBm (5 W)   ▾");check(live,"power");press("20 dBm (0.1 W)");
    press("20 dBm (0.1 W)   ▾");press("37 dBm (5 W)");
    press("+");press("Tx 1501 Hz");check(live,"frequency");
    for(QString ch:QStringList{"1","4","0","0","Apply","-","Tx 1400 Hz","Cancel"}) press(ch);
    auto water=live.childAt(512,138);
    assert(water && water->width()==960);
    for(int x:{0,959,480}){
        QMouseEvent tap(QEvent::MouseButtonPress,QPointF(x,50),Qt::RightButton,Qt::RightButton,Qt::NoModifier);
        QApplication::sendEvent(water,&tap);
        press(x==0?"Tx 1400 Hz":x==959?"Tx 1600 Hz":"Tx 1500 Hz");
        press("Cancel");
    }
    auto touch=[&](QEvent::Type type,int x=360){
        QMouseEvent e(type,QPointF(x,50),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                      type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(water,&e);
    };
    auto waitHold=[]{
        QEventLoop loop;
        QTimer::singleShot(620,&loop,&QEventLoop::quit);
        loop.exec();
    };
    auto graph=static_cast<wspr::Graph*>(water);
    touch(QEvent::MouseButtonPress);
    touch(QEvent::MouseButtonRelease);
    waitHold();
    assert(graph->tone==1500);
    touch(QEvent::MouseButtonPress);
    touch(QEvent::MouseMove,373);
    waitHold();
    touch(QEvent::MouseButtonRelease);
    assert(graph->tone==1500);
    touch(QEvent::MouseButtonPress);
    touch(QEvent::MouseMove,368);
    assert(graph->tone==1500);
    waitHold();
    assert(graph->tone==1475);
    touch(QEvent::MouseButtonRelease);
    press("Tx 1475 Hz");press("Cancel");
    touch(QEvent::MouseButtonPress,600);
    state["tx_locked"]=true;state["tx"]=true;state["monitoring"]=true;
    state["armed"]=true;state["burst_hz"]=1500;live.ingest(state);
    assert(water->isEnabled());
    waitHold();
    assert(graph->tone==1525);
    touch(QEvent::MouseButtonRelease);
    QMouseEvent clickAgain(QEvent::MouseButtonDblClick,QPointF(120,50),Qt::RightButton,Qt::RightButton,Qt::NoModifier);
    QApplication::sendEvent(water,&clickAgain);
    assert(graph->tone==1425);
    check(live,"tx-next-frequency");
    press("Next 1425 Hz");press("Cancel");
    press("Halt Tx");press("Stop Monitor");
    state["tx_locked"]=false;state["tx"]=false;state["monitoring"]=false;
    state["armed"]=false;state.remove("burst_hz");live.ingest(state);
    press("Map");check(live,"live-map");press("Back");
    press("Setup");check(live,"setup");
    press("Upgrade from USB");check(live,"wspr-upgrade");press("Check Again");press("Cancel");
    press("Uninstall");check(live,"wspr-uninstall");press("Cancel");
    press("Select band     20 m   ▾");check(live,"operating-bands");
    press("40 m     7.038600 MHz");
    press("TX Audio Calibration");
    state["preview"]=QJsonObject{{"band","40"},{"state","missing"}};
    live.ingest(state);
    check(live,"calibration-40");
    for(auto band:state["dials"].toObject().keys()){
        press(band+" m");
        auto b=live.childAt(32+43,194);
        assert(b && b->isEnabled());
        state["preview"]=QJsonObject{{"band",band},{"state","missing"}};
        live.ingest(state);
        bool selected=false;
        for(auto key:live.findChildren<QPushButton*>())
            if(key->isVisible() && key->text()==band+" m") selected=key->isChecked();
        assert(selected);
    }
    press("Back");press("Select band     40 m   ▾");press("20 m     14.095600 MHz");
    press("-");press("1499 Hz");press("Cancel");press("+");
    QString current="37 dBm (5 W)";
    for(QString text:QStringList{"40 dBm (10 W)","43 dBm (20 W)",
            "47 dBm (50 W)","50 dBm (100 W)","20 dBm (0.1 W)","23 dBm (0.2 W)",
            "27 dBm (0.5 W)","30 dBm (1 W)","33 dBm (2 W)","37 dBm (5 W)"}) {
        press(current+"   ▾");press(text);current=text;
    }
    auto boxes=live.findChildren<QCheckBox*>();
    int visible=0;
    for(auto box:boxes)if(box->isVisible()){
        bool before=box->isChecked();
        box->click();assert(box->isChecked()!=before);
        box->click();++visible;
    }
    assert(visible==4); // Hopping, WSPRnet, PSK Reporter and TX lookup.
    press("Schedule");check(live,"schedule");
    auto balanced=live.findChild<QCheckBox*>("balanced");
    assert(balanced && balanced->isChecked());
    balanced->click();check(live,"schedule-standard");balanced->click();press("Done");
    press("K1ABC");press("W");press("1");press("Backspace");check(live,"entry");press("Cancel");
    press("FN42");check(live,"grid");press("Cancel");
    press("20 %");check(live,"pct");press("Cancel");

    press("Remote Password");
    auto waitLogin=[&](QString expected){
        auto l=live.findChild<QLabel*>("k4PasswordState");
        for(int n=0;n<300 && l->text()!=expected;++n){qApp->processEvents();QThread::msleep(10);}
        if(l->text()!=expected)qFatal("Password state %s",qPrintable(l->text()));
    };
    waitLogin("Not saved");
    auto field=live.findChild<QLineEdit*>("k4PasswordInput");
    assert(field->echoMode()==QLineEdit::Password);
    press("Caps");press("A");press("Caps");press("b");press("Symbols");press("!");
    press("Space");press("Backspace");assert(field->text()=="Ab!");
    press("Show");assert(field->echoMode()==QLineEdit::Normal);
    press("Hide");assert(field->echoMode()==QLineEdit::Password);
    check(live,"symbols");press("Letters");press("Save Password");waitLogin("Saved");
    assert(field->text().isEmpty());
    check(live,"login");press("Forget");check(live,"forget");press("Keep Password");
    waitLogin("Saved");press("Forget");press("Forget Password");waitLogin("Not saved");
    press("Back");press("TX Audio Calibration");check(live,"calibration");
    press("Practice simulation");press("Calibrate");check(live,"practice");press("Stop");
    press("K4 TEST measurement");
    state["monitoring"]=true;
    state["status"]="Measuring K4 ALC in TEST";
    state["calibration"]=QJsonObject{{"running",true},{"alc",4},{"drive",-26.5}};
    live.ingest(state);check(live,"measuring");
    state["monitoring"]=false;
    state["status"]="Calibration saved for 20m";
    state["calibration"]=QJsonObject{{"state","saved"},{"source","WSPR"}};
    live.ingest(state);check(live,"calibrated");
    press("Back");press("Cancel");press("TX Calibration");press("Back");
    live.hide();
    state["muf"]=QJsonObject{{"code","AU930"},{"km",1876},{"mhz",24.8},{"epoch",double(QDateTime::currentSecsSinceEpoch())}};
    auto site=state["muf"].toObject();
    site["name"]="Austin, TX, USA";site["lat"]=30.4;site["lon"]=-97.7;
    state["ionosondes"]=QJsonArray{site};
    state["regional"]=QJsonObject{{"epoch",site["epoch"]},{"mufd",24.8},{"fof2",7.5}};
    QJsonArray sectors;
    for(int i=0;i<24;i++){
        QJsonArray row;
        for(int j=0;j<13;j++)row.append(7.5+j*(i<12?1.4:.8));
        sectors.append(row);
    }
    auto model=state["regional"].toObject();model["sectors"]=sectors;state["regional"]=model;
    assert(wspr::wsprOffset(1250) && wspr::wsprOffset(1750));
    assert(!wspr::wsprOffset(1249) && !wspr::wsprOffset(1751));
    auto updated=state["paths"].toArray();
    auto sampleSpot=updated[0].toObject();
    sampleSpot["epoch"]=double(QDateTime::currentSecsSinceEpoch()-300);
    updated[0]=sampleSpot;
    sampleSpot["epoch"]=double(QDateTime::currentSecsSinceEpoch()-600);
    sampleSpot["freq"]=14097051;
    updated.append(sampleSpot);
    state["paths"]=updated;
    QJsonObject worldState{{"settings",QJsonObject{{"view","WSPR"},{"band","20"},{"solar",true},{"units","km"}}},
        {"grid","FN42"},{"stationGrid","FN42"},{"call","K1ABC"},{"paths",updated},{"dials",state["dials"]},
        {"feeds",QJsonObject{{"model",state["regional"]},{"sensors",QJsonObject{{"sites",state["ionosondes"]}}}}}};
    world.present();world.ingest(worldState);check(world,"world");
    assert(!qApp->property("k4.world.night.jpg").value<QImage>().isNull());
    assert(!qApp->property("k4.world.day.jpg").value<QImage>().isNull());
    auto chart=static_cast<wspr::SpotMap*>(world.findChild<QWidget*>("spotMap"));
    auto detail=world.findChild<QWidget*>("mapDetail");
    auto tapMap=[&](QPointF p){
        QMouseEvent down(QEvent::MouseButtonPress,p,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QMouseEvent up(QEvent::MouseButtonRelease,p,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(chart,&down);QApplication::sendEvent(chart,&up);
        assert(detail && detail->isVisible());
    };
    auto containsDetail=[&](QString text){
        for(auto l:detail->findChildren<QLabel*>())if(l->text().contains(text))return true;
        return false;
    };
    tapMap(chart->screenPoint(chart->reports.paths[0].remote)+QPointF(0,-20));
    assert(containsDetail("14.097116 MHz") && containsDetail("Japan"));
    check(world,"world-station");
    for(auto b:detail->findChildren<QPushButton*>())if(b->text()=="Next")b->click();
    assert(containsDetail("14.097051 MHz"));
    chart->showRecent(state["dials"].toObject());
    assert(containsDetail("20 m") && containsDetail("2 spots") && containsDetail("min ago"));
    check(world,"world-activity");
    auto layer=world.findChild<QPushButton*>("mufLayer");
    layer->click();assert(!detail->isVisible());check(world,"world-muf");
    assert(chart->skip>0 && chart->skip<3000 && chart->observed>10000);
    assert(chart->skip==1200 && chart->firstReturn[0]<chart->firstReturn[180]);
    world.findChild<QPushButton*>("mapBand10")->click();
    assert(chart->skip==-2 && !chart->observed);
    world.findChild<QPushButton*>("mapBand40")->click();
    assert(chart->skip==0);
    world.findChild<QPushButton*>("mapBand20")->click();
    qApp->processEvents();
    tapMap(chart->screenPoint({-97.7,30.4}));
    assert(containsDetail("24.8 MHz") && containsDetail("Austin"));
    check(world,"world-muf-details");
    layer->click();assert(!detail->isVisible());
    QPointF qth=chart->reports.home;
    auto start=chart->screenPoint(qth);
    auto wheel=[&](int delta){
        QWheelEvent event(start,chart->mapToGlobal(start.toPoint()),QPoint(),QPoint(0,delta),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(chart,&event);
        assert(event.isAccepted());
    };
    wheel(120);wheel(120);
    assert(QLineF(start,chart->screenPoint(qth)).length()<1.);
    check(world,"world-zoom");
    QMouseEvent begin(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(chart,&begin);
    QPointF end=start+QPointF(70,45);
    QMouseEvent move(QEvent::MouseMove,end,Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(chart,&move);
    QMouseEvent release(QEvent::MouseButtonRelease,end,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(chart,&release);
    assert(QLineF(end,chart->screenPoint(qth)).length()<1.);
    check(world,"world-pan");
    wheel(-120);
    for(auto b:world.findChildren<QPushButton*>())if(b->isVisible() && b->text()=="Reset")b->click();
    assert(chart->screenPoint(qth)==start);
    auto drag=[&](int dx){
        QPointF a(dx>0?100:860,190),b=a+QPointF(dx,0);
        QMouseEvent down(QEvent::MouseButtonPress,a,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QMouseEvent motion(QEvent::MouseMove,b,Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
        QMouseEvent up(QEvent::MouseButtonRelease,b,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        for(auto e:{&down,&motion,&up})QApplication::sendEvent(chart,e);
    };
    for(int dx:{480,-480}){
        for(int n=0;n<5;++n)drag(dx);
        assert(qAbs(chart->screenPoint({180,0}).x()-480)<.01);
        assert(qAbs(chart->screenPoint({-180,0}).x()-480)<.01);
        check(world,"world-pacific");
        drag(dx);
        assert(chart->screenPoint(qth)==start);
    }
    world.hide();
    QFile dataFile("worldtest.json");
    auto ts=double(QDateTime::currentSecsSinceEpoch());
    QJsonObject event{{"settings",QJsonObject{{"view","Conditions"},{"band","All"},{"solar",true},{"units","km"}}},
        {"grid","FN42"},{"stationGrid","FN42"},{"call","K1ABC"},{"paths",state["paths"]},{"dials",state["dials"]},{"since",ts-7200}};
    if(dataFile.open(QIODevice::ReadOnly))event=QJsonDocument::fromJson(dataFile.readAll()).object();
    auto feeds=event["feeds"].toObject(),solar=feeds["solar"].toObject();
    QJsonArray forecast;
    for(int i=1;i<=20;i++)forecast.append(QJsonArray{double((qint64(ts)/10800+i)*10800),2.+(i%8)*.33});
    solar["forecast"]=forecast;feeds["solar"]=solar;event["feeds"]=feeds;
    QJsonArray areas{"Western US","Central US","Eastern US","Alaska","Western Canada","Central Canada","Eastern Canada","Greenland","Central America","Caribbean","South America","Hawaii","Western Europe","Northern Europe","Southern Europe","Eastern Europe","Western Asia","Central Asia","Southern Asia","Russia","Eastern Asia","South-Eastern Asia","Japan & Korea","Melanesia","Northern Africa","Western Africa","Middle Africa","Eastern Africa","Southern Africa","Australia","New Zealand","Antarctica","Unknown region"};
    event["alertAreas"]=areas;
    auto prefs=event["settings"].toObject();
    prefs["alerts"]=true;prefs["alertRx"]=true;prefs["alertTx"]=true;prefs["alertXray"]=true;
    prefs["alertRegions"]=areas;prefs["alertBands"]=QJsonArray{"160","80","40","30","20","17","15","12","10","6"};
    event["settings"]=prefs;
    wspr::IdleTest::run(&host,event);
    wspr::WorldPanel atlas(&host,true);
    event["utcOffset"]=-28800;
    event["tx"]=false;event["armed"]=false;
    atlas.present();atlas.ingest(event);
    auto localClock=atlas.findChild<QLabel*>("stationClock");
    auto localDate=atlas.findChild<QLabel*>("stationDate");
    auto localNow=QDateTime::currentDateTimeUtc().addSecs(-28800);
    assert(localClock->text()==localNow.toString("HH:mm 'local'"));
    assert(localDate->text()==localNow.toString("dd MMM yyyy"));
    atlas.ingest({{"utcOffset",QJsonValue::Null},{"grid",""}});
    assert(localClock->text()=="--:-- local" && localDate->text()=="Set grid");
    atlas.ingest(event);
    auto chart2=static_cast<wspr::SpotMap*>(atlas.findChild<QWidget*>("spotMap"));
    auto push=[&](QString name){
        for(auto b:atlas.findChildren<QPushButton*>())if(b->isVisible() && (b->text()==name || b->objectName()==name)){
            b->click();qApp->processEvents();return;
        }
        qFatal("Missing control %s",qPrintable(name));
    };
    check(atlas,"atlas");
    push("mapBand40");check(atlas,"atlas-40");
    push("Full map");check(atlas,"atlas-full");push("Exit full");
    push("WSPR");push("mapBandAll");check(atlas,"atlas-spots");
    push("Heatmap");check(atlas,"atlas-heat");
    push("Replay");assert(chart2->timeCursor);check(atlas,"atlas-replay");push("Live");
    push("Heatmap");push("RX + TX");
    for(auto r:chart2->reports.paths)assert(!r.tx);
    push("RX");for(auto r:chart2->reports.paths)assert(r.tx);
    // NOAA examples from the K4. The last interval alone is not daily Ap.
    const qint64 midnight=1797638400;
    QJsonArray intervals;
    for(int ap:{3,4,4,12,3,4,7,5})
        intervals.append(QJsonArray{double(midnight+10800*intervals.size()),1.,ap});
    assert(wspr::dailyAp(intervals,midnight+86399).isEmpty());
    auto day=wspr::dailyAp(intervals,midnight+86400);
    assert(day.size()==1 && day.first().toArray()[1].toInt()==5);
    intervals[7]=QJsonArray{double(midnight+7*10800),2.,7};
    assert(wspr::dailyAp(intervals,midnight+86400).first().toArray()[1].toInt()==6);
    intervals.removeAt(1);
    intervals.append(intervals.first());
    intervals.append(QJsonArray{double(midnight+86400),1.,4});
    assert(wspr::dailyAp(intervals,midnight+2*86400).isEmpty());
    push("Solar");check(atlas,"atlas-solar");
    for(auto name:{"A","Kp","Forecast","X-ray","Aurora","Absorption"}){
        push(name);check(atlas,QString("atlas-")+name);
    }
    push("Activity");check(atlas,"atlas-away");push("View activity map");check(atlas,"atlas-away-map");
    push("Setup");check(atlas,"atlas-setup");
    push("Display options");check(atlas,"display-default");
    for(QString main:{"K4","WSPR","WorldView"})for(QString ext:{"K4","WSPR","WorldView"}){
        push("main_"+main);push("external_"+ext);
        assert(atlas.findChild<QPushButton*>("main_"+main)->isChecked());
        assert(atlas.findChild<QPushButton*>("external_"+ext)->isChecked());
        assert(atlas.findChild<QPushButton*>("idle_5")->isEnabled()==(main!="K4"));
        assert(atlas.findChild<QPushButton*>("externalIdle_0")->isEnabled()==(ext!="K4"));
        assert(atlas.findChild<QPushButton*>("mainFull_regular")->isVisible()==(main=="WorldView"));
        assert(atlas.findChild<QPushButton*>("externalFull_full")->isVisible()==(ext=="WorldView"));
    }
    push("externalFull_full");
    push("external_options");check(atlas,"idle-setup");
    assert(!atlas.findChild<QPushButton*>("showOnK4")->isVisible());
    push("show_mode_Adaptive");push("show_maps_Paths");push("show_maps_MUF");push("show_maps_Aurora");
    push("show_overlay_");check(atlas,"idle-adaptive");
    auto example=atlas.findChild<QLabel*>("adaptiveExample");
    assert(example->isVisible() && example->text().endsWith("1 min, then your previous map returns."));
    push("show_seconds_15");
    assert(example->text().endsWith("15 s, then your previous map returns."));
    push("show_seconds_60");
    push("show_events_");check(atlas,"idle-events");push("Done");
    push("show_choose_");check(atlas,"idle-bands");push("show_band_20");push("Done");
    wspr::IdleTest::checkDraft(atlas);
    assert(atlas.findChild<QPushButton*>("mainFull_regular")->isChecked());
    check(atlas,"idle-map-options");
    push("mainFull_full");push("externalFull_regular");
    push("main_WSPR");push("idle_2");push("externalIdle_10");check(atlas,"display-grid");
    push("main_WorldView");push("externalIdle_0");check(atlas,"display-world");push("Done");push("Cancel");
    push("Setup");push("Display options");
    for(auto b:atlas.findChildren<QPushButton*>())if(b->text()=="K4 default")assert(b->isChecked());
    push("Done");
    {
        QRect lcd(0,0,1024,600);
        assert(!wspr::independentOutput("HDMI-1",lcd,lcd));
        assert(!wspr::independentOutput("HDMI-1",lcd,{1000,0,1920,1080}));
        assert(!wspr::independentOutput("eDP-1",lcd,{1024,0,1280,720}));
        assert(wspr::independentOutput("HDMI-1",lcd,{1024,0,1920,1080}));
        wspr::MonitorMap output(nullptr,true);
        auto fullEvent=event;
        auto fullPrefs=prefs;fullPrefs["externalFull"]=true;fullPrefs["view"]="WSPR";
        fullEvent["settings"]=fullPrefs;
        output.panel->ingest(fullEvent);
        auto hdmiMap=output.panel->findChild<QWidget*>("idleMap");
        assert(hdmiMap->size()==output.panel->size());
        output.panel->findChild<QPushButton*>("idleSize")->click();
        output.panel->ingest(fullEvent);
        assert(hdmiMap->height()<output.panel->height());
        output.panel->suspendMonitor();output.panel->resumeMonitor();
        assert(hdmiMap->size()==output.panel->size());
        output.panel->ingest(event);assert(hdmiMap->height()<output.panel->height());
        wspr::WorldPanel idlePanel(&host,true);
        fullPrefs["mainFull"]=true;fullEvent["settings"]=fullPrefs;
        idlePanel.present(true);idlePanel.ingest(fullEvent);
        assert(idlePanel.findChild<QWidget*>("idleMap")->height()==534);
        check(idlePanel,"idle-full-lcd");
        idlePanel.hide();idlePanel.present();
        assert(idlePanel.findChild<QWidget*>("spotMap")->height()==302);
        idlePanel.hide();
        wspr::WorldPanel local(&host,true);
        auto localState=event;
        auto localCfg=prefs;
        localCfg["main"]="K4";localCfg["external"]="K4";
        localCfg["idle"]=1;localCfg["mainFull"]=false;
        localState["settings"]=localCfg;
        local.present();local.ingest(localState);
        auto tap=[&](QString key){
            for(auto b:local.findChildren<QPushButton*>())if(b->isVisible() && (b->objectName()==key || b->text()==key)){
                b->click();qApp->processEvents();return;
            }
            qFatal("Missing LCD control %s",qPrintable(key));
        };
        assert(!wspr::externalScreen());
        tap("Setup");tap("Display options");tap("main_WorldView");tap("mainFull_full");
        check(local,"radio-only-display");
        tap("main_options");tap("show_mode_Rotate");tap("show_seconds_15");
        for(QString key:{"WSPR","RX","TX","MUF","Paths","Openings","Aurora","Absorption","Greyline"}){
            auto b=local.findChild<QPushButton*>("show_maps_"+key);
            assert(b && b->isVisible());
            if(!b->isChecked())b->click();
        }
        tap("show_skip_");check(local,"radio-only-rotation");
        tap("showOnK4");
        assert(local.findChild<QWidget*>("idleMap")->isVisible());
        check(local,"radio-only-playing");tap("Next");tap("Pause");tap("Resume");tap("Exit full");
        check(local,"radio-only-regular");tap("K4");assert(!local.isVisible());
        local.present();tap("Setup");tap("Display options");tap("main_options");
        assert(local.findChild<QPushButton*>("show_mode_Rotate")->isChecked());
        tap("Cancel");tap("Done");tap("Cancel");local.hide();
        wspr::MonitorGrid grid(nullptr);
        QJsonArray decodes;
        for(int n=0;n<38;++n)decodes.append(QJsonArray{"","1420",-17+n%12,.2,14.097116+n*.000001,0,
            n%2?"JA1ABC":"W1AW",n%2?"PM95":"FN31",30});
        grid.receive({{"grid","FN42"},{"history",decodes},{"band","20"},{"monitoring",true},{"status","Receiving"}});
        wspr::MainGrid front(&host);
        front.present({{"grid","FN42"},{"history",decodes},{"band","20"},{"monitoring",true},{"status","Receiving"}});
        check(front,"idle-main-grid");front.hide();
        for(auto size:{QSize(1280,720),QSize(1920,1080)}){
            output.resize(size);grid.resize(size);output.show();grid.show();app.processEvents();
            assert(output.panel->size()==size && output.transform().isIdentity());
            assert(output.panel->graphicsProxyWidget()->size()==QSizeF(size));
            assert(output.grab().save(QString("external-world-%1.png").arg(size.height())));
            output.panel->ingest(fullEvent);app.processEvents();
            assert(hdmiMap->size()==size);
            check(*output.panel,QString("native-%1").arg(size.height()),true);
            assert(output.grab().save(QString("external-full-%1.png").arg(size.height())));
            output.panel->ingest(event);
            assert(grid.grab().save(QString("external-grid-%1.png").arg(size.height())));
        }
        for(auto size:{QSize(2560,1440),QSize(3840,2160)}){
            output.panel->monitorSize(size);output.panel->ingest(fullEvent);
            assert(hdmiMap->size()==size);
            auto button=output.panel->findChild<QPushButton*>("idleSize");
            assert(button->height()<70 && output.panel->rect().contains(button->geometry()));
        }
    }
    push("On   ·   Alert Setup    ›");check(atlas,"alert-setup-parent");push("Done");
    push("Upgrade from USB");check(atlas,"atlas-upgrade");push("Cancel");
    push("Uninstall");check(atlas,"atlas-uninstall");push("Cancel");
    push("setting");check(atlas,"atlas-keyboard");push("Cancel");push("Cancel");
    event["grid"]="";event["stationGrid"]="";event["paths"]=QJsonArray();event["feeds"]=QJsonObject();
    atlas.ingest(event);push("Conditions");check(atlas,"atlas-offline");
    auto conf=event["settings"].toObject();conf["regional"]=true;conf["units"]="mi";
    conf["lines"]=true;conf["rings"]=true;
    event["settings"]=conf;event["grid"]="FN31";event["call"]="";
    auto reg=sampleSpot;reg["public"]=true;reg["nearTx"]=false;
    event["public"]=QJsonArray{reg};atlas.ingest(event);push("WSPR");push("My station");
    push("TX");assert(chart2->reports.paths.size()==1 && chart2->reports.paths.first().regional);
    check(atlas,"atlas-regional");
    conf["alerts"]=true;event["settings"]=conf;
    QJsonArray alerts;
    auto secondReceiver=reg;secondReceiver["rx_sign"]="N1ABC";secondReceiver["rx_loc"]="FN32";
    for(int i=0;i<8;i++)alerts.append(QJsonObject{{"id",i+1},
        {"region","Western Europe"},{"source","Regional"},{"reports",QJsonArray{reg,secondReceiver}},
        {"context",QJsonArray{updated[1]}},{"grid","FN31"},{"first",ts-7200},
        {"band",i%2?"10":"20"},{"direction",i%2?"":"NE"},{"current",i<2},{"last",ts-i*3600},{"unread",true}});

    conf["alertRx"]=true;conf["alertTx"]=true;conf["alertXray"]=true;conf["alertRegional"]=true;
    event["settings"]=conf;
    event["inbox"]=alerts;atlas.ingest(event);push("Conditions");
    check(atlas,"alerts-badge");push("Alerts 8");check(atlas,"alerts-list");
    push("Active   2");check(atlas,"alerts-active");
    push("History   6");check(atlas,"alerts-history");push("Clear History");
    check(atlas,"alerts-confirm");push("Cancel");push("Unread   8");
    push("Alert Setup");check(atlas,"alert-setup");push("pickAreas");check(atlas,"alert-areas");
    push("Clear all");push("Done");push("Save");check(atlas,"alert-empty");
    push("pickAreas");push("Select all");push("Done");
    atlas.findChild<QCheckBox*>("alertRegional")->click();
    push("Save");push("Alert Setup");assert(!atlas.findChild<QCheckBox*>("alertRegional")->isChecked());push("Cancel");
    push("Next");check(atlas,"alerts-page2");push("Previous");push("alertRow0");
    check(atlas,"opening-focus");
    auto focus=static_cast<wspr::SpotMap*>(atlas.findChild<QWidget*>("openingMap"));
    assert(focus->reports.paths.size()==2);
    auto dot=focus->screenPoint(focus->reports.paths.first().remote);
    QMouseEvent dotDown(QEvent::MouseButtonPress,dot,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QMouseEvent dotUp(QEvent::MouseButtonRelease,dot,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(focus,&dotDown);QApplication::sendEvent(focus,&dotUp);
    bool two=false;
    for(auto l:focus->findChildren<QLabel*>())if(l->isVisible() && l->text()=="1 / 2")two=true;
    assert(two);push("Close");
    push("Stations");check(atlas,"opening-stations");
    push("evidence0");check(atlas,"opening-report");push("‹ Alerts");push("Mark all read");push("Back");push("Full map");push("Alerts");check(atlas,"alerts-read");
    push("History   6");push("Clear History");push("Delete inactive alerts");
    check(atlas,"alerts-cleared");push("History   0");push("Active   2");
    push("Back");push("Exit full");
    QJsonArray many;
    for(int i=1;i<=1307;++i){
        auto row=alerts.first().toObject();row["id"]=i;row["current"]=i<5;row["unread"]=i>58;many.append(row);
    }
    event["inbox"]=many;atlas.ingest(event);push("openAlerts");
    atlas.ingest(QJsonObject{{"error","Could not save alert changes. Try again."}});
    auto visibleNote=[&](QString text){
        for(auto l:atlas.findChildren<QLabel*>())if(l->isVisible() && l->text()==text)return true;
        return false;
    };
    assert(visibleNote("Could not save alert changes. Try again."));
    check(atlas,"alerts-large");push("Mark all read");
    assert(visibleNote("All alerts read."));
    check(atlas,"alerts-large-read");push("History   1303");push("Clear History");check(atlas,"alerts-large-confirm");push("Cancel");push("Back");
    QJsonObject sun{{"id",93},{"source","Elevated X-rays"},{"current",false},{"status","Historical"},
        {"first",ts-7200},{"last",ts-6500},{"xray",QJsonObject{{"points",QJsonArray{QJsonArray{ts-7400,.000001},QJsonArray{ts-7200,.00002}}}}}};
    event["inbox"]=QJsonArray{sun};atlas.ingest(event);
    push("openAlerts");push("History   1");push("alertRow0");check(atlas,"opening-solar");push("‹ Alerts");push("Back");
    QFile real("detail-replay.json");
    if(real.open(QIODevice::ReadOnly)){
        atlas.ingest(QJsonDocument::fromJson(real.readAll()).object());
        push("WSPR");push("+");auto before=chart2->view();
        push("openAlerts");push("alertRow0");
        auto m=static_cast<wspr::SpotMap*>(atlas.findChild<QWidget*>("openingMap"));
        check(atlas,"opening-k4-replay");
        for(auto &path:m->reports.paths)assert(m->rect().contains(m->screenPoint(path.remote).toPoint()));
        push("Show all");check(atlas,"opening-context");push("Focus");
        push("Propagation");check(atlas,"opening-propagation");
        push("Stations");check(atlas,"opening-real-stations");push("‹ Opening");push("‹ Alerts");
        push("Unread   1");push("alertRow0");check(atlas,"opening-prediction");push("‹ Alerts");push("Back");
        assert(chart2->view()==before);
    }
}
