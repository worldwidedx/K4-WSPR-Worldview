#include "stationkeyboard.h"
#pragma once
#include "decodegrid.h"
#include "maintenance.h"
#include <QApplication>
#include <QJsonDocument>
#include <QLabel>
#include <QLocalSocket>
#include <QPushButton>
#include <QTimer>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QMap>
#include <QProgressBar>
#include "wsprpassword.h"
#include <functional>
#include <cstring>

namespace wspr {
// Nominal K4 PC settings from driver.POWER, not a live wattmeter reading.
inline QString txPowerLabel(int dbm) {
    static const QMap<int,QString> watts{{20,"0.1"},{23,"0.2"},{27,"0.5"},{30,"1"},
        {33,"2"},{37,"5"},{40,"10"},{43,"20"},{47,"50"},{50,"100"}};
    if(!watts.contains(dbm)) return "--";
    return QString("%1 dBm (%2 W)").arg(dbm).arg(watts.value(dbm));
}

class Graph final : public QWidget {
    static constexpr int columns=960, rows=70, axis=23;
    QImage image{columns,rows,QImage::Format_RGB32};
    int previous[columns]={};
    double persistence[columns]={};
    bool primed=false;
    QTimer hold;
    QPoint pressPos;
    int pressHz=1500;
    void commit() {
        if(isVisible() && isEnabled() && select) select(pressHz);
    }
    bool event(QEvent *e) override {
        switch(e->type()) {
        case QEvent::Hide: case QEvent::Leave: case QEvent::UngrabMouse:
        case QEvent::TouchCancel: case QEvent::WindowDeactivate: case QEvent::EnabledChange:
            hold.stop();
            break;
        default: break;
        }
        return QWidget::event(e);
    }
public:
    int tone=1500;
    void clear(){
        image.fill(QColor("#07182a"));
        primed=false;
        std::fill_n(persistence,columns,0.);
        update();
    }
    std::function<void(int)> select;
    void mousePressEvent(QMouseEvent *e) override {
        hold.stop();
        pressPos=e->pos();
        pressHz=1400+qRound(200.*qBound(0,e->x(),width()-1)/qMax(1,width()-1));
        if(e->button()==Qt::RightButton) commit();
        else if(e->button()==Qt::LeftButton) hold.start();
        e->accept();
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        mousePressEvent(e);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if(!rect().contains(e->pos()) || (e->pos()-pressPos).manhattanLength()>12)
            hold.stop();
        e->accept();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        hold.stop();
        e->accept();
    }
    explicit Graph(QWidget *p):QWidget(p) {
        setFixedSize(columns,axis+rows);
        image.fill(QColor("#07182a"));
        // KUI delivers touchscreen contact as left mouse input, as in K4-FT8.
        hold.setSingleShot(true);
        hold.setTimerType(Qt::PreciseTimer);
        hold.setInterval(500);
        connect(&hold,&QTimer::timeout,this,&Graph::commit);
    }
    void push(const QJsonArray &levels) {
        if(levels.size()!=columns)return;
        auto data=image.bits();
        const auto stride=image.bytesPerLine();
        std::memmove(data+stride,data,stride*(rows-1));
        auto pixels=reinterpret_cast<QRgb*>(data);
        for(int x=0;x<columns;++x){
            int v=qBound(0,levels[x].toInt(),255);
            // Neighbouring bins contribute to confidence only.
            double local=0;
            for(int i=-6;i<=6;i++)local+=levels[qBound(0,x+i,columns-1)].toInt()/13.;
            double &avg=persistence[x];
            avg+=.22*(local-avg);
            double support=qBound(0.,(avg-25)/24.,1.);
            double factor=qBound(0.,(v-35)/75.,1.);
            v=qRound(v*(.22+.78*qMax(factor,support)));
            if(primed)v=v<70?(v+previous[x]+1)/2:(3*v+previous[x]+2)/4;
            previous[x]=v;
            static const QColor colors[]={QColor("#030b1c"),QColor("#091c40"),QColor("#104880"),
                QColor("#008eb1"),QColor("#42dac2"),QColor("#b1e763"),QColor("#ffda50"),
                QColor("#ff782e"),QColor("#fff5da")};
            const auto &a=colors[v/32], &b=colors[v/32+1];
            auto blend=[v](int lo,int hi){return lo+(hi-lo)*(v%32)/32;};
            pixels[x]=qRgb(blend(a.red(),b.red()),blend(a.green(),b.green()),blend(a.blue(),b.blue()));
        }
        primed=true;
        update();
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.drawImage(0,axis,image);
        p.setPen(QColor("#9dbbd2"));
        QFont f=font(); f.setPixelSize(15);p.setFont(f);
        for(int i=0;i<=8;i++) {
            int x=i*(width()-1)/8;
            p.drawText(QRect(qBound(0,x-34,width()-68),0,68,21),Qt::AlignCenter,QString::number(1400+i*25));
            p.fillRect(x,22,1,height()-22,QColor(220,240,255,42));
        }
        int x=qRound((tone-1400)*(width()-1)/200.);
        p.fillRect(x,21,1,height()-21,QColor(255,91,74,220));
        p.fillRect(x-7,21,15,4,QColor("#ff5b4a"));
    }
};

class Live : public QWidget {
    QLocalSocket socket;
    QTimer timer;
    int session=0;
    QJsonObject cfg, draft, state;
    QJsonArray rows,paths;
    qint64 rev=-1,serial=-1;
    bool editing=false, saving=false;
    int offset=0;
    QString key,typed;
    QElapsedTimer errorAge;
    QString error;
    QWidget *main,*setup,*keyboard,*schedule,*geo,*powerMenu,*numberPad;
    QWidget *password,*calibration,*bandMenu;
    QString calibrationBand;
    QHash<QString,QPushButton*> calChoices,operatingChoices;
    QLabel *calBand,*calState,*calDetail,*calHelp,*calDrive;
    QProgressBar *alc;
    QPushButton *measure,*simulate,*startCal,*stopCal,*calBack;
    bool practice=false;
    QElapsedTimer demo;
    QPushButton *mainPower,*mainHz,*down,*up;
    QMap<int,QPushButton*> choices;
    QLabel *number,*numberTitle;
    QLineEdit *stationInput;
    QString numberHint() const {
        return key=="hz"?"1400-1600 Hz":key=="pct"?"0-100 %":"0-1440 min";
    }
    QString numberText() const {
        return typed.isEmpty()?numberHint():typed+(key=="hz"?" Hz":key=="pct"?" %":" min");
    }
    int pendingHz=-1;
    SpotMap *map;
    Graph *graph;
    QLabel *dial,*utc,*report,*stat,*caption,*summary,*entry,*editStatus,*dormantNote,*settings,*net,*legend;

    static constexpr int pageSize=7;
    QLabel *cells[pageSize][9],*signalInfo;
    QPushButton *enable,*monitor,*next,*options,*save,*cal,*tune;
    QHash<QString,QPushButton*> controls;
    QHash<QString,QCheckBox*> checks;
    QHash<QString,QCheckBox*> bands;
    QStringList bandList{"160","80","40","30","20","17","15","12","10","6"};
    using Action=std::function<void()>;
    QLabel *label(QWidget *page,QRect r,QString s,int size=18,QString color="#e5f2ff") {
        auto l=new QLabel(s,page);
        l->setTextFormat(Qt::PlainText);
        l->setGeometry(r);
        l->setAlignment(Qt::AlignLeft|Qt::AlignVCenter);
        l->setStyleSheet(QString("font:bold %1px 'DejaVu Sans';color:%2").arg(size).arg(color));
        return l;
    }
    void put(QLabel *l,QString s){
        l->setText(l->fontMetrics().elidedText(s,Qt::ElideRight,l->width()));
    }
    QPushButton *button(QWidget *p,QRect r,QString s,Action a) {
        auto b=new QPushButton(s,p);
        b->setGeometry(r);
        connect(b,&QPushButton::clicked,this,a);
        return b;
    }
    Maintenance *maintenance=nullptr;
    void page(QWidget *target) {
        maintenance->setVisible(target==maintenance);
        for(auto p:{main,setup,keyboard,schedule,geo,powerMenu,numberPad,password,calibration,bandMenu}) p->setVisible(p==target);
        updateView();
    }
    void send(QString op) {
        if(socket.state()!=QLocalSocket::ConnectedState) return;
        QJsonObject cmd{{"op",op},{"revision",double(rev)}};
        if(op=="poll" && !isVisible()){
            cmd["hidden"]=true;
            cmd["session"]=session;
        }
        if(op=="save") {cmd["config"]=draft;saving=true;}
        if(op=="calibrate")cmd["band"]=calibrationBand;
        if(!calibration->isHidden())cmd["preview"]=calibrationBand;
        socket.write(QJsonDocument(cmd).toJson(QJsonDocument::Compact)+"\n");
    }
    void poll() {
        if(socket.state()==QLocalSocket::UnconnectedState) {
            rev=-1;
            socket.connectToServer("/run/k4-wspr/station.sock");
        } else if(socket.state()==QLocalSocket::ConnectedState && socket.bytesToWrite()<2048) send("poll");
        updateView();
    }
    void enter(QString field) {
        if(field=="hz" || field=="pct" || field=="idle"){
            key=field;
            typed.clear();
            number->setText(numberHint());
            numberTitle->setText(key=="hz"?"WSPR   /   TX AUDIO FREQUENCY":key=="pct"?"WSPR   /   TX PCT":"WORLDVIEW   /   IDLE MINUTES");
            page(numberPad);
            return;
        }
        key=field; typed.clear();
        entry->setText(field=="call"?"Callsign":"Grid");
        stationInput->setText(draft[field].toString());
        page(keyboard);
        stationInput->setFocus();
        stationInput->selectAll();
    }
    int frequency() const {
        return editing ? draft["hz"].toInt() : pendingHz>=0 ? pendingHz : cfg["hz"].toInt(1500);
    }
    void adjust(QString field,int value) {
        if(editing) {
            draft[field]=value;
            showDraft();
            return;
        }
        if(!graph->isEnabled()) return;
        if(fixture) cfg[field]=value;
        else {
            if(socket.state()!=QLocalSocket::ConnectedState) return;
            if(field=="hz") pendingHz=value;
            QJsonObject cmd{{"op","tx_setting"},{"field",field},{"value",value},{"revision",double(rev)}};
            socket.write(QJsonDocument(cmd).toJson(QJsonDocument::Compact)+"\n");
        }
        updateView();
    }
    QPushButton *stepper(QWidget *p,int x,int y,int delta) {
        auto b=button(p,{x,y,52,46},delta>0?"+":"-",[this,delta]{
            int value=qBound(1400,frequency()+delta,1600);
            if(value!=frequency())adjust("hz",value);
        });
        b->setAutoRepeat(true);
        b->setAutoRepeatDelay(400);
        b->setAutoRepeatInterval(110);
        return b;
    }
    void pickPower(){
        int selected=(editing?draft:cfg)["power"].toInt();
        for(auto i=choices.begin();i!=choices.end();++i) i.value()->setChecked(i.key()==selected);
        page(powerMenu);
    }
    void makePickers(){
        auto back=[this]{page(editing?setup:main);};
        for(auto p:{powerMenu,numberPad}){
            button(p,{848,42,144,50},"Cancel",back);
            auto halt=button(p,{32,510,152,52},"Halt Tx",[this,back]{send("halt");back();});
            halt->setObjectName("halt");
        }
        label(powerMenu,{32,42,704,50},"WSPR   /   TX POWER",23);
        label(powerMenu,{122,114,790,40},"One selection sets K4 output and the power reported in your beacon.",18,"#a6bdcf");
        int i=0;
        for(int dbm:{20,23,27,30,33,37,40,43,47,50}){
            auto b=button(powerMenu,{122+400*(i/5),165+64*(i%5),380,64},txPowerLabel(dbm),
                          [this,dbm,back]{adjust("power",dbm);back();});
            b->setObjectName("powerChoice");
            b->setCheckable(true);
            choices[dbm]=b;
            ++i;
        }
        numberTitle=label(numberPad,{32,42,734,50},"WSPR   /   TX AUDIO FREQUENCY",23);
        number=label(numberPad,{310,100,404,54},"",26,"#ffcb52");
        number->setAlignment(Qt::AlignCenter);
        for(int i=0;i<10;i++){
            auto digit=QString::number((i+1)%10);
            button(numberPad,{302+143*(i==9?1:i%3),167+81*(i/3),134,70},digit,[this,digit]{
                if(typed.size()<4) typed+=digit;
                number->setText(numberText());
            });
        }
        button(numberPad,{302,410,134,70},"Delete",[this]{
            typed.chop(1);number->setText(numberText());
        });
        button(numberPad,{588,410,134,70},"Apply",[this,back]{
            int value=typed.toInt();
            int high=key=="hz"?1600:key=="pct"?100:1440;
            if(typed.isEmpty() || value<(key=="hz"?1400:0) || value>high) {
                typed.clear();number->setText("Enter "+numberHint());return;
            }
            adjust(key,value);back();
        })->setObjectName("primary");
    }
    QString dialText(QString band) const {
        int dial=state["dials"].toObject()[band].toInt();
        return dial?QString::number(dial/1e6,'f',6)+" MHz":QString();
    }
    void pickOperatingBand(){
        for(auto band:bandList){
            auto b=operatingChoices[band];
            b->setText(band+" m     "+dialText(band));
            b->setChecked(draft["band"].toString()==band);
        }
        page(bandMenu);
    }
    void showDraft(){
        for(auto i=controls.begin();i!=controls.end();++i) {
            auto v=draft[i.key()];
            QString k=i.key();
            auto b=i.value();
            b->setCheckable(v.isBool());
            if(k=="power") b->setText(txPowerLabel(v.toInt())+"   ▾");
            else if(k=="band") b->setText("Select band     "+v.toString()+" m   ▾");
            else if(v.isBool()) b->setChecked(v.toBool());
            else {
                auto text=v.toVariant().toString();
                b->setText(text.isEmpty()?"Enter":text+(k=="hz"?" Hz":
                           k=="pct"?" %":k=="idle"?" min":""));
            }
        }
        for(auto i=checks.begin();i!=checks.end();++i) i.value()->setChecked(draft[i.key()].toBool());
        for(auto i=bands.begin();i!=bands.end();++i) {
            auto id=i.key().split("/");
            i.value()->setChecked(draft[id[0]].toArray().contains(id[1]));
        }
    }
    void openCalibration(){
        calibrationBand=(editing?draft:cfg)["band"].toString();
        practice=false;demo.invalidate();
        page(calibration);
        send("poll");
    }
    void makeRadioSetup(){
        button(password,{32,40,118,48},"Back",[this]{page(setup);});
        label(password,{174,40,680,48},"WSPR   /   REMOTE PASSWORD",22);
        auto login=new WsprPasswordPage(password);
        login->setGeometry(32,102,960,464);
        login->setStyleSheet(
          "QLabel{font:17px 'DejaVu Sans';color:#e4edf3;background:transparent}"
          "QLineEdit{background:#101e2a;color:white;font:21px 'DejaVu Sans';border:1px solid #526a7e;"
          "border-radius:4px;padding:6px;min-height:30px} QLineEdit:focus{border:2px solid #78dfbc}"
          "QPushButton{font:bold 17px 'DejaVu Sans';padding:4px 9px;min-height:32px}"
          "QPushButton:disabled{color:#8493a1;background:#141d27}");
        calBack=button(calibration,{32,40,118,48},"Back",[this]{
            demo.invalidate();page(editing?setup:main);
        });
        label(calibration,{174,40,700,48},"WSPR   /   TX AUDIO CALIBRATION",22);
        measure=button(calibration,{32,110,286,50},"K4 TEST measurement",[this]{
            practice=false;demo.invalidate();updateView();
        });
        simulate=button(calibration,{332,110,257,50},"Practice simulation",[this]{
            practice=true;updateView();
        });
        for(auto b:{measure,simulate})b->setCheckable(true);
        calBand=label(calibration,{605,110,387,50},"",20,"#ffcb52");
        for(int i=0;i<bandList.size();++i){
            QString band=bandList[i];
            auto b=button(calibration,{32+i*97,174,87,48},band+" m",[this,band]{
                calibrationBand=band;
                demo.invalidate();
                updateView();
                send("poll");
            });
            b->setCheckable(true);
            calChoices[band]=b;
        }
        calState=label(calibration,{32,230,950,34},"",20);
        calDetail=label(calibration,{32,267,950,34},"",17,"#a6bdcf");
        calHelp=label(calibration,{32,315,953,60},"",18);
        calHelp->setWordWrap(true);
        alc=new QProgressBar(calibration);
        alc->setGeometry(32,394,681,44);alc->setRange(0,10);
        alc->setAlignment(Qt::AlignCenter);
        alc->setStyleSheet("QProgressBar{color:white;background:#101e2a;border:1px solid #526a7e;"
            "font:bold 17px 'DejaVu Sans';text-align:center} QProgressBar::chunk{background:#297864}");
        calDrive=label(calibration,{733,394,260,44},"",18);
        startCal=button(calibration,{32,482,334,60},"Calibrate in K4 TEST",[this]{
            if(practice) {demo.start();updateView();}
            else {errorAge.invalidate();send("calibrate");}
        });
        startCal->setObjectName("primary");
        stopCal=button(calibration,{384,482,162,60},"Stop",[this]{
            if(practice){demo.invalidate();updateView();}
            else send("stop");
        });
    }
    void showCalibration(bool connected,bool active,QString status){
        auto current=state["calibration"].toObject();
        bool running=current["running"].toBool();
        if(running)calibrationBand=state["band"].toString();
        auto c=calibrationBand==state["band"].toString()?current:state["preview"].toObject();
        bool loaded=calibrationBand==state["band"].toString() || c["band"].toString()==calibrationBand;
        if(!loaded)c=QJsonObject();
        QString kind=c["state"].toString();
        bool saved=kind=="saved" || kind=="measured";
        bool demoRunning=practice && demo.isValid() && demo.elapsed()<2400;
        measure->setChecked(!practice);simulate->setChecked(practice);
        simulate->setEnabled(!running);measure->setEnabled(!demoRunning);
        calBack->setEnabled(!running);
        for(auto band:bandList){
            calChoices[band]->setChecked(band==calibrationBand);
            calChoices[band]->setEnabled(!active && !demoRunning);
        }
        put(calBand,calibrationBand+" m    /    "+dialText(calibrationBand));
        QString description="This band needs a measured calibration.";
        if(saved)description=c["source"].toString()+" measurement saved for this band."+
            (kind=="saved"?"   Audio settings checked on Monitor.":"   Audio settings match.");
        if(kind=="mismatch")description="TX audio settings have changed. Recalibrate.";
        if(kind=="unavailable")description="Cannot read saved calibration.";
        if(!loaded)description="Checking saved calibration…";
        if(running)description="Measurement in progress. Press Stop to cancel.";
        if(!connected)description="Station service offline";
        if(practice)description=demoRunning?"Simulating calibration":demo.isValid()?"Practice complete":"Practice calibration";
        put(calState,description);
        if(!running && status.startsWith("Calibration saved for ") && status!="Calibration saved for "+calibrationBand+"m")
            status.clear();
        put(calDetail,practice?"Practice does not save a live TX measurement.":status);
        calHelp->setText(practice?"The ALC meter and drive level are simulated. The K4 stays in receive.":
            "The K4 keys in TEST to measure TX audio. An external amplifier relay may switch. The measured level is saved for this band.");
        int stage=demo.isValid()?qMin(4,int(demo.elapsed()/600)+1):0;
        alc->setFormat(practice?"Simulated ALC   %v":"Measured ALC   %v");
        alc->setValue(practice?stage:qBound(0,c["alc"].toInt(),10));
        put(calDrive,practice?QString("Drive   %1 dB").arg(-32+stage*2):
            c["drive"].isDouble()?QString("Drive   %1 dB").arg(c["drive"].toDouble()):"");
        startCal->setText(practice?"Calibrate":saved?"Recalibrate in K4 TEST":"Calibrate in K4 TEST");
        startCal->setEnabled(!active && connected && !demoRunning && (practice || loaded));
        stopCal->setEnabled(demoRunning || running);
    }
    void makeSetup() {
        auto heading=[this](int x,int y,QString text){
            auto l=label(setup,{x,y,300,32},text);
            l->setStyleSheet("color:#ffcc55;font:17px 'DejaVu Sans'");
        };
        auto divider=[this](QRect r){
            label(setup,r,"")->setStyleSheet("background:#29404d");
        };
        label(setup,{30,40,218,48},"WSPR   /   SETUP",21);
        button(setup,{251,40,203,48},"Remote Password",[this]{page(password);});
        button(setup,{465,40,235,48},"TX Audio Calibration",[this]{openCalibration();});
        button(setup,{712,40,124,48},"Cancel",[this]{editing=false;page(main);});
        save=button(setup,{850,40,142,48},"Save",[this]{send("save");});
        save->setObjectName("primary");
        divider({30,102,962,2});
        divider({336,120,1,380});divider({659,120,1,380});
        heading(32,118,"STATION");
        heading(360,118,"TRANSMIT");
        heading(683,118,"REPORTING");
        auto field=[this](QString k,QString title,int x,int y,Action action) {
            auto l=label(setup,{x,y,288,24},title);
            l->setStyleSheet("font:17px 'DejaVu Sans';color:#a6bdcf");
            controls[k]=button(setup,{x,y+26,282,45},"",action);
            controls[k]->setObjectName("field");
        };
        field("call","Callsign",32,163,[this]{enter("call");});
        field("grid","Grid",32,248,[this]{enter("grid");});
        field("band","Operating band",32,333,[this]{pickOperatingBand();});
        controls["band"]->setObjectName("primary");
        button(bandMenu,{32,40,118,48},"Back",[this]{page(setup);});
        label(bandMenu,{175,40,780,48},"WSPR   /   OPERATING BAND",22);
        for(int i=0;i<bandList.size();++i){
            QString band=bandList[i];
            auto b=button(bandMenu,{32+(i/5)*490,113+(i%5)*78,470,64},"",[this,band]{
                draft["band"]=band;
                showDraft();
                page(setup);
            });
            b->setCheckable(true);
            operatingChoices[band]=b;
        }
        label(bandMenu,{32,509,960,52},"Band Hopping uses the schedule when enabled.",17,"#a6bdcf");
        field("power","Power",360,163,[this]{pickPower();});
        field("hz","Tx frequency (1400-1600 Hz)",360,248,[this]{enter("hz");});
        controls["hz"]->setGeometry(419,274,164,46);
        stepper(setup,360,274,-1);
        stepper(setup,590,274,1);
        field("pct","Tx Pct (0-100%)",360,333,[this]{enter("pct");});
        auto toggle=[this](QString k,QString caption,int x,int y,int w) {
            auto box=new QCheckBox(caption,setup);
            box->setGeometry(x,y,w,50);
            connect(box,&QCheckBox::clicked,this,[this,k](bool on){draft[k]=on;updateView();});
            checks[k]=box;
        };
        toggle("dormant","Dormant mode",32,439,282);
        checks["dormant"]->setObjectName("wsprDormant");
        toggle("hop","Band Hopping",360,439,169);
        button(setup,{530,440,113,48},"Schedule",[this]{page(schedule);});
        toggle("wsprnet","Upload to WSPRnet",683,160,307);
        toggle("psk","Upload to PSK Reporter",683,217,307);
        toggle("lookup","Fetch TX reports",683,274,307);
        heading(683,338,"WSPR + WORLDVIEW");
        button(setup,{683,379,307,49},"Upgrade from USB",[this]{page(maintenance);maintenance->open(false);});
        button(setup,{683,440,307,49},"Uninstall",[this]{page(maintenance);maintenance->open(true);});
        divider({30,513,962,1});
        dormantNote=label(setup,{32,517,958,26},"",16,"#ffcc55");
        editStatus=label(setup,{32,544,958,26},"",17,"#a6bdcf");

        button(schedule,{849,40,142,48},"Done",[this]{page(setup);});
        label(schedule,{32,40,760,48},"WSPR   /   BAND HOPPING",23);
        QStringList keys{"dawn","bands","dusk","night","rxonly"};
        QStringList names{"Sunrise","Day","Sunset","Night","RX only"};
        for(int i=0;i<bandList.size();++i) {
            auto band=bandList[i];int x=187+i*81;
            label(schedule,{x,112,75,37},band+" m",16,"#ffcc55")->setAlignment(Qt::AlignCenter);
            for(int j=0;j<keys.size();++j){
                QString k=keys[j];
                int y=159+62*j;
                if(i==0)label(schedule,{32,y,145,54},names[j],18);
                auto box=new QCheckBox(schedule);
                box->setGeometry(x+10,y,55,54);
                box->setStyleSheet("QCheckBox{padding-left:15px}");
                bands[k+"/"+band]=box;
                connect(box,&QCheckBox::clicked,this,[this,k,band](bool checked){
                    QJsonArray result;
                    for(auto v:draft[k].toArray())if(v.toString()!=band)result.append(v);
                    if(checked)result.append(band);
                    draft[k]=result;
                });
            }
        }
        auto balanced=new QCheckBox("Balanced TX",schedule);
        balanced->setObjectName("balanced");
        balanced->setGeometry(32,473,174,52);
        checks["balanced"]=balanced;
        auto help=label(schedule,{218,473,774,52},"",17,"#a6bdcf");
        auto explain=[help](bool on){
            help->setText(on?"Transmit on each eligible band before repeating.":"Use WSJT-X timing and coordinated band selection.");
        };
        connect(balanced,&QCheckBox::toggled,this,explain);
        connect(balanced,&QCheckBox::clicked,this,[this](bool on){draft["balanced"]=on;});
        explain(false);
        label(schedule,{32,531,940,36},"Sunrise and sunset cover one hour each. Empty periods pause monitoring.",17,"#a6bdcf");
        entry=label(keyboard,{32,42,960,44},"",23,"#ffcb52");
        stationInput=new QLineEdit(keyboard);
        stationInput->setGeometry(32,94,960,54);
        stationInput->setMaxLength(6);
        stationInput->setStyleSheet("QLineEdit{background:#101e2a;color:white;font:22px sans-serif;border:1px solid #78dfbc;padding:6px}");
        stationKeyboard(keyboard,stationInput);
        auto accept=[this]{
            draft[key]=stationInput->text().trimmed().toUpper();
            showDraft();page(setup);
        };
        connect(stationInput,&QLineEdit::returnPressed,this,accept);
        button(keyboard,{32,491,193,64},"Save",accept);
        button(keyboard,{237,491,193,64},"Cancel",[this]{page(setup);});
    }
    void makeMain() {
        button(main,{32,40,96,49},"Back",[this]{hide();});
        dial=label(main,{146,40,367,49},"",23,"#ffca55");
        utc=label(main,{523,40,199,49},"",21);
        button(main,{730,40,116,49},"Map",[this]{page(geo);});
        options=button(main,{858,40,134,49},"Setup",[this]{
            editing=true;draft=cfg;showDraft();page(setup);
        });
        graph=new Graph(main);graph->setGeometry(32,95,960,93);
        int col[]={34,130,199,277,427,510,695,815,905,995};
        auto titles=decodeTitles();
        for(int c=0;c<9;++c){
            int width=col[c+1]-col[c]-4;
            label(main,{col[c],192,width,24},titles[c],16,"#96b9d2");
            for(int r=0;r<pageSize;++r)
                cells[r][c]=label(main,{col[c],217+r*21,width,21},"",17,c==5?"#72e2bd":"#e5f2ff");
        }
        graph->select=[this](int hz){adjust("hz",hz);};
        down=stepper(main,32,371,-1);
        mainHz=button(main,{90,371,146,46},"",[this]{enter("hz");});
        mainHz->setObjectName("field");
        up=stepper(main,242,371,1);
        mainPower=button(main,{308,371,221,46},"",[this]{pickPower();});
        mainPower->setObjectName("field");
        settings=label(main,{545,371,295,23},"",16,"#acd0ea");
        signalInfo=label(main,{545,394,295,23},"",16,"#acd0ea");
        button(main,{850,371,66,46},"<",[this]{offset=qMax(0,offset-pageSize);updateView();});
        button(main,{926,371,66,46},">",[this]{if(offset+pageSize<rows.size())offset+=pageSize;updateView();});
        auto action=[this](int i,QString text,QString op){
            return button(main,{32+i*194,430,184,51},text,[this,op]{send(op);});
        };
        auto toggle=[this](int i,QString text,QString field,QString on,QString off){
            auto b=new QPushButton(text,main);
            b->setGeometry(32+i*194,430,184,51);
            b->setCheckable(true);
            // A transmission can finish between press and release. Never turn
            // an intended halt into an arm command when the state changes.
            connect(b,&QPushButton::pressed,this,[this,b,field]{
                b->setProperty("wasActive",state[field].toBool());
            });
            connect(b,&QPushButton::clicked,this,[this,b,field,on,off]{
                bool active=state[field].toBool();
                b->setChecked(active);
                if(b->property("wasActive").toBool()==active)send(active?off:on);
            });
            return b;
        };
        monitor=toggle(0,"Monitor","monitoring","monitor","stop");
        action(1,"Erase","erase");
        enable=toggle(2,"Enable Tx","armed","arm","halt");
        next=action(3,"Tx Next","next");
        tune=action(4,"Tune","tune");
        cal=button(main,{32,495,187,64},"TX Calibration",[this]{openCalibration();});
        stat=label(main,{234,488,757,40},"",19,"#ffcb52");
        net=label(main,{234,528,757,38},"",16,"#9fc9e5");
        next->setCheckable(true);
        enable->setObjectName("enable");
    }
    void makeMap(){
        button(geo,{32,40,105,50},"Back",[this]{page(main);});
        caption=label(geo,{153,40,275,50},"",22,"#ffca55");
        summary=label(geo,{435,40,554,50},"",17);
        map=new SpotMap(geo,411);
        map->setObjectName("spotMap");
        map->move(32,98);
        legend=label(geo,{32,515,240,50},"",17,"#6fe2c0");
        report=label(geo,{280,515,304,50},"",17,"#ffcb52");
        button(geo,{592,517,58,49},"−",[this]{map->zoom(1./1.5);});
        button(geo,{658,517,100,49},"Reset",[this]{map->zoom(0);});
        button(geo,{766,517,58,49},"+",[this]{map->zoom(1.5);});
        button(geo,{840,517,152,49},"Halt Tx",[this]{send("halt");})->setObjectName("halt");
    }
    void updateView() {
        auto now=QDateTime::currentDateTimeUtc();
        auto clock=now.toString("HH:mm:ss 'UTC'");
        auto station=cfg["call"].toString();
        QString grid=cfg["grid"].toString();
        bool connected=!cfg.isEmpty() && (fixture || socket.state()==QLocalSocket::ConnectedState);
        bool active=state["monitoring"].toBool(),armed=state["armed"].toBool();
        auto network=state["net"].toObject();
        auto link=[&](QString name){return cfg[name].toBool()?network[name].toString("waiting"):QString("off");};
        QString status=connected?state["status"].toString():"Station service offline";
        if(errorAge.isValid() && errorAge.elapsed()<5000)status=error;
        if(!geo->isHidden()){
            put(caption,"WSPR MAP   "+station);
            put(summary,status);
            int tx=0,rx=0;
            for(auto &r:map->reports.paths) r.tx?tx++:rx++;
            put(legend,QString("RX   %1 stations heard").arg(rx));
            put(report,QString("TX   %1 heard me   /   %2").arg(tx).arg(link("lookup")));
            if(lastMinute!=now.time().minute()) {lastMinute=now.time().minute();map->update();}
        }
        if(!calibration->isHidden())showCalibration(connected,active,status);
        if(editing){
            save->setEnabled(connected && !saving);
            put(dormantNote,!draft["dormant"].toBool()?"Dormant mode is off. WSPR stays awake when closed.":
                draft["lookup"].toBool()?"Fetch TX reports keeps WSPR awake. Turn it off to sleep when closed.":
                "WSPR sleeps when closed. Monitoring, TX and pending uploads keep running.");
            put(editStatus,status);
        }
        bool adjustable=connected && !state["tx_locked"].toBool() && !state["tx"].toBool();
        graph->setEnabled(connected);
        for(auto b:{mainHz,down,up}) b->setEnabled(connected);
        mainPower->setEnabled(adjustable);
        if(!editing && ((!adjustable && !powerMenu->isHidden()) || (!connected && !numberPad->isHidden())))page(main);
        if(main->isHidden())return;
        utc->setText(clock);
        put(dial,"WSPR   "+state["band"].toString()+" m   "+QString::number(state["dial"].toInt()/1e6,'f',6));
        if(graph->tone!=frequency()){graph->tone=frequency();graph->update();}
        mainHz->setText(QString(state["burst_hz"].isDouble() && state["burst_hz"].toInt()!=graph->tone?
            "Next %1 Hz":"Tx %1 Hz").arg(graph->tone));
        mainPower->setText(txPowerLabel(cfg["power"].toInt())+"   ▾");
        put(settings,QString("%1  %2    Tx Pct %3%").arg(station,grid).arg(cfg["pct"].toInt()));
        put(signalInfo,QString("%1    %2").arg(cfg["hop"].toBool()?"Hopping":"Fixed",
            active?QString::number(state["level"].toInt())+" dBFS":""));
        if(active) status+="   "+QString::number(now.toSecsSinceEpoch()%120)+"/120 s";
        if(armed)status=(state["tx"].toBool()?"TRANSMITTING   ":"TX enabled   ")+status;
        put(stat,status);
        put(net,"WSPRnet "+link("wsprnet")+"    PSK Reporter "+link("psk")+"    TX reports "+link("lookup")+"   "+network["decoder"].toString());
        bool monitoring=active && state["operation"].toString("monitor")=="monitor";
        monitor->setText(monitoring?"Stop Monitor":"Monitor");
        enable->setText(armed?"Halt Tx":"Enable Tx");
        monitor->setChecked(monitoring);enable->setChecked(armed);next->setChecked(state["once"].toBool());
        monitor->setEnabled(connected && (!active || monitoring));
        for(auto b:{options,tune,cal}) b->setEnabled(connected && !active);
        bool measured=state["calibration"].toObject()["state"].toString()=="measured";
        if(active && !armed && !measured && !state["tx_locked"].toBool())
            put(stat,status+"   /   Stop for TX Audio Calibration");
        enable->setEnabled(connected && (armed || (monitoring && measured && adjustable)));
        next->setEnabled(connected && monitoring && armed && !state["once"].toBool());
        if(offset>=rows.size())offset=0;
        for(int i=0;i<pageSize;i++) {
            auto r=rows.at(i+offset).toArray();
            for(int c=0;c<9;c++){
                put(cells[i][c],decodeCell(r,c,grid));
            }
        }
    }
    int lastMinute=-1;
    bool fixture;
public:

    void ingest(QJsonObject event){
        if(!isVisible() && event["parked"].toBool() && event["session"].toInt()==session)
            timer.stop();
        if(state["band"]!=event["band"])graph->clear();
        state=event;
        cfg=state["config"].toObject();
        if(cfg["hz"].toInt()==pendingHz || (event["reply"].toString()=="tx_setting" &&
           !event["error"].toString().isEmpty())) pendingHz=-1;
        if(event.contains("history")){
            rev=event["revision"].toInt();
            rows=event["history"].toArray();
            paths=event["paths"].toArray();
            map->sites=event["ionosondes"].toArray();
            map->regional=event["regional"].toObject();
            map->reports.load(cfg["call"].toString(),cfg["grid"].toString(),paths);
            map->update();
        }
        if(serial!=state["serial"].toInt()){
            serial=state["serial"].toInt();
            graph->push(state["levels"].toArray());
        }
        auto fault=event["error"].toString();
        if(!fault.isEmpty()){error=fault;errorAge.restart();}
        if(saving && event["reply"].toString()=="save"){
            saving=false;
            if(fault.isEmpty()){editing=false;page(main);}
        }
        updateView();
    }
    // The K4 meters and panadapter are native windows. As in Games, keep
    // every page in one transient window above those native surfaces.
    void present() {
        ++session;
        if (auto host=parentWidget()) move(host->mapToGlobal(QPoint()));
        show();
        raise();
        activateWindow();
        if(!fixture && !timer.isActive()){timer.start(500);poll();}
    }
    explicit Live(QWidget *parent,bool test=false):
        QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint),
        fixture(test){
        setFixedSize(1024,600);
        setObjectName("LiveWSPR");
        setAttribute(Qt::WA_StyledBackground);
        setStyleSheet("#LiveWSPR{background:#07121e} QPushButton{background:#172f43;color:#f1f8ff;"
          "border:1px solid #486985;border-radius:6px;font:bold 18px 'DejaVu Sans'}"
          "QPushButton:disabled{color:#8ea2b3} QPushButton:checked{background:#16634e;color:white}"
          "QPushButton#enable:checked{background:#b82f39;color:white} QPushButton#halt{color:#ff9b94}"
          "QPushButton#field{text-align:left;background:#101e29;color:white;font:19px 'DejaVu Sans';"
          "padding-left:10px;border:none;border-bottom:1px solid #7892a3;border-radius:0}"
          "QPushButton#primary{background:#113641;color:#59e8fc;border-color:#25798a}"
          "QPushButton#primary:disabled{background:#141d27;color:#8493a1;border-color:#344655}"
          "QPushButton#powerChoice{background:#101e29;border:none;border-radius:0;border-bottom:1px solid #355063;"
          "text-align:left;padding-left:36px;font:21px 'DejaVu Sans'}"
          "QPushButton#powerChoice:checked,QPushButton#powerChoice:pressed{color:#64e9ff;background:#153949;border-left:5px solid #59d5e5;padding-left:31px}"
          "QCheckBox{color:#e7f0f9;spacing:10px;background:transparent;font:17px 'DejaVu Sans'}"
          "QCheckBox::indicator{width:22px;height:22px;background:#101e28;border:1px solid #758997;border-radius:3px}"
          "QCheckBox::indicator:checked{background:#59d5e5;border:5px solid #1d5360;width:14px;height:14px}"
          "QPushButton:pressed,QPushButton#field:pressed{background:#34759b}");
        main=new QWidget(this);geo=new QWidget(this);setup=new QWidget(this);
        keyboard=new QWidget(this);schedule=new QWidget(this);
        powerMenu=new QWidget(this);numberPad=new QWidget(this);
        password=new QWidget(this);calibration=new QWidget(this);
        bandMenu=new QWidget(this);
        maintenance=new Maintenance(this,[this]{page(setup);});
        for(auto p:{main,geo,setup,keyboard,schedule,powerMenu,numberPad,password,calibration,bandMenu})p->setGeometry(rect());
        makeMain();makeSetup();makeMap();makePickers();makeRadioSetup();
        page(main);
        if(test)return;
        connect(&socket,&QLocalSocket::connected,this,[this]{send("poll");});
        connect(&socket,&QLocalSocket::readyRead,this,[this]{
            while(socket.canReadLine()) ingest(QJsonDocument::fromJson(socket.readLine()).object());
        });
        connect(&socket,&QLocalSocket::disconnected,this,[this]{saving=false;rev=-1;pendingHz=-1;updateView();});
        connect(&timer,&QTimer::timeout,this,[this]{poll();});
        timer.start(500);poll();
    }
};
}
