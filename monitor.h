#pragma once
#include "worldpanel.h"
#include "decodegrid.h"
#include <QWheelEvent>
#include <QGraphicsView>
#include <QGraphicsProxyWidget>
#include <QPointer>
#include <QProcess>

namespace wspr {
class MonitorMap final:public QGraphicsView {
    QGraphicsProxyWidget *proxy=nullptr;
    void resizeEvent(QResizeEvent *e) override {
        QGraphicsView::resizeEvent(e);
        if(!proxy)return;
        auto size=viewport()->size().expandedTo(QSize(1024,600));
        panel->monitorSize(size);
        proxy->setMinimumSize(size);
        proxy->setMaximumSize(size);
        proxy->resize(size);
        setSceneRect(QRectF(QPointF(),size));
        resetTransform();
        if(size!=viewport()->size())fitInView(sceneRect(),Qt::KeepAspectRatio);
    }
    void mouseMoveEvent(QMouseEvent *e)override{
        panel->monitorMotion();
        QGraphicsView::mouseMoveEvent(e);
    }
    void mousePressEvent(QMouseEvent *e)override{
        panel->monitorMotion();
        QGraphicsView::mousePressEvent(e);
    }
public:
    WorldPanel *panel;
    MonitorMap(QWidget *parent,bool test=false):QGraphicsView(parent){
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setBackgroundBrush(QColor("#07121e"));
        setRenderHints(QPainter::TextAntialiasing|QPainter::SmoothPixmapTransform|QPainter::Antialiasing);
        setScene(new QGraphicsScene(this));
        setMouseTracking(true);viewport()->setMouseTracking(true);
        panel=new WorldPanel(nullptr,test,true);
        proxy=scene()->addWidget(panel);
        setSceneRect(0,0,1024,600);
    }
};

class MonitorGrid final:public QWidget {
    friend struct MonitorTest;
    QJsonArray history;
    QString stationGrid,status;
    int first=0;
    int rowHeight()const{return qMax(24,qMin(width()/34,height()/21));}
    int rows()const{return qMax(1,height()/rowHeight()-4);}
    void wheelEvent(QWheelEvent *e)override{
        first=qBound(0,first-3*e->angleDelta().y()/120,qMax(0,history.size()-rows()));
        update();e->accept();
    }
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);
        const int h=rowHeight(),w=width(),size=w==960 && height()==532?17:qMax(12,h*54/100);
        p.fillRect(rect(),QColor("#0a141c"));
        auto text=[&](QRect r,QString s,QColor color,int px,bool bold=false){
            QFont f("DejaVu Sans");f.setPixelSize(px);f.setBold(bold);p.setFont(f);p.setPen(color);
            p.drawText(r,Qt::AlignLeft|Qt::AlignVCenter,p.fontMetrics().elidedText(s,Qt::ElideRight,r.width()));
        };
        auto now=QDateTime::currentDateTimeUtc();
        text({h/2,0,w/5,2*h},"WSPR","#72e2bd",h*8/10,true);
        text({w/5,0,w*4/5-5*h,2*h},status,"#c2d4e0",size);
        text({w-5*h,0,5*h,2*h},now.toString("HH:mm 'UTC'"),"#ffcf75",size,true);
        const auto titles=decodeTitles();
        static const int cols[]={16,106,183,265,440,530,694,790,870,960};
        for(int i=-1;i<rows() && first+i<history.size();++i){
            const bool header=i<0;
            const int y=(3+i)*h;
            p.fillRect(0,y,w,h,QColor(header?"#162732":i%2?"#101f29":"#0a141c"));
            const auto row=history.at(first+i).toArray();
            for(int j=0;j<9;++j){
                int left=cols[j]*w/960;
                text({left,y,cols[j+1]*w/960-left-h/5,h},header?titles[j]:decodeCell(row,j,stationGrid),
                    header?"#96b9d2":j==5?"#72e2bd":"#e5f2ff",header?size*9/10:size,header||j==5);
            }
        }
        if(history.isEmpty())text({h,5*h,w-2*h,2*h},"No WSPR decodes to display.","#c2d4e0",size);
        else text({h/2,height()-h,w-h,h},QString("%1-%2 of %3 decodes").arg(first+1)
            .arg(qMin(first+rows(),history.size())).arg(history.size())+
            (history.size()>rows()?"     |     Scroll to browse":""),"#a7bac6",size*9/10);
    }
public:
    explicit MonitorGrid(QWidget *p):QWidget(p){}
    void receive(const QJsonObject &data){
        history=data["history"].toArray();
        stationGrid=data["grid"].toString();
        auto band=data["band"].toString();
        status=data["status"].toString()=="Offline"?"WSPR service offline":
            !data["monitoring"].toBool()?"Monitoring off":
            band+" m     |     "+(data["tx"].toBool()?"TX":"RX")+"     "+data["status"].toString();
        first=qMin(first,qMax(0,history.size()-rows()));
        update();
    }
};
}

namespace wspr {
class DisplayTimer {
    QElapsedTimer elapsed;
    QString selected;
    int minutes=0;
public:
    void reset(){elapsed.start();}
    bool timed()const{return minutes>0;}
    bool due(qint64 ms)const{return selected!="K4" && ms>=60000LL*minutes;}
    QString current(QString choice,int delay){
        if(selected!=choice || minutes!=delay){
            selected=choice;minutes=delay;reset();
        }
        return due(elapsed.elapsed())?selected:QStringLiteral("K4");
    }
};

class MainGrid final:public QWidget {
    MonitorGrid *table;
public:
    explicit MainGrid(QWidget *parent):QWidget(parent,Qt::Tool|Qt::FramelessWindowHint|Qt::NoDropShadowWindowHint){
        setFixedSize(1024,600);
        setAutoFillBackground(true);
        auto colors=palette();colors.setColor(QPalette::Window,QColor("#0a141c"));setPalette(colors);
        table=new MonitorGrid(this);
        table->setGeometry(32,38,960,532);
    }
    void present(const QJsonObject &data){
        if(!isVisible())move(parentWidget()->mapToGlobal(QPoint()));
        table->receive(data);
        if(!isVisible()){show();raise();activateWindow();}
    }
};

// Lives exclusively in KUI PAN. The output is a child of the stock external
// panadapter window, never an independently placed top-level window.
class MonitorController final:public QObject {
    friend struct MonitorTest;
    std::function<QRect()> bounds=[](){
        auto s=externalScreen();
        return s?s->geometry():QRect();
    };
    std::function<bool(QWidget*)> isPane=[](QWidget *w){return w->inherits("OglRxPan");};
    QLocalSocket socket;
    QTimer tick;
    QElapsedTimer response;
    DisplayTimer idle;
    QString mode;
    QPointer<QWidget> host,view;
    QPointer<MonitorMap> mapView;
    QPointer<MonitorGrid> grid;
    QProcess resolution;
    bool requested=false;
    void nativeMode(bool on){
        if(on==requested || QGuiApplication::platformName()!="xcb")return;
        if(!on){
            requested=false;
            resolution.closeWriteChannel();
        }else if(resolution.state()==QProcess::NotRunning){
            requested=true;
            resolution.start("/usr/bin/python3",{"-I","-B","/opt/k4-world/worldservice.py","--hdmi"});
        }
    }
    QVector<QPointer<QWidget>> concealed;
    bool valid(QWidget *w)const{
        return w && w->isVisible() && bounds().contains(QRect(w->mapToGlobal({0,0}),w->size()));
    }
    void release(){
        nativeMode(false);
        if(view){
            view->hide();
            // Keep the embedded scene tied to the PAN window's lifetime.
            // Destroying a live proxy on a mode change crashes KUI on R40.
            if(view.data()==mapView.data())mapView->panel->suspendMonitor();
            else view->deleteLater();
        }
        view=nullptr;grid=nullptr;host=nullptr;
        for(auto &w:concealed)if(w)w->show();
        concealed.clear();
    }
    bool eventFilter(QObject *watched,QEvent *e)override{
        if(mapView && view.data()==mapView.data() && mapView->isVisible() &&
           (e->type()==QEvent::MouseButtonPress || e->type()==QEvent::TouchBegin || e->type()==QEvent::Wheel))return false;
        if(idle.timed() && (e->type()==QEvent::MouseButtonPress || e->type()==QEvent::TouchBegin ||
                           e->type()==QEvent::KeyPress || e->type()==QEvent::Wheel)){
            idle.reset();
            if(view && view->isVisible()){
                mode="K4";
                release();
                return true;
            }
        }
        if(watched==host && view){
            if(e->type()==QEvent::Hide || e->type()==QEvent::Move || e->type()==QEvent::Resize){
                if(!valid(host))view->hide();
                else view->setGeometry(host->rect());
            }
        }
        return false;
    }
    void apply(){
        if(mode!="WorldView" && mode!="WSPR")return release();
        if(!bounds().isValid())return release();
        if(view && (!valid(host) || bool(grid)!=(mode=="WSPR")))release();
        QList<QWidget*> pans;
        for(auto w:qApp->allWidgets())if(isPane(w) && w->isVisible())pans.append(w);
        if(!view){
            for(auto p:pans)if(valid(p->window())){host=p->window();break;}
            if(!host)return;
            if(mode=="WorldView"){
                if(!mapView || mapView->parentWidget()!=host)mapView=new MonitorMap(host);
                else mapView->panel->resumeMonitor();
                mapView->panel->exitIdle=[this]{idle.reset();mode="K4";release();};
                view=mapView.data();
            }
            else {grid=new MonitorGrid(host);view=grid.data();}
            view->setGeometry(host->rect());
        }
        view->show();view->raise();
        nativeMode(mode=="WorldView");
        for(auto p:pans){
            if(p->window()!=host || p==host)continue;
            auto branch=p;
            while(branch->parentWidget() && branch->parentWidget()!=host)branch=branch->parentWidget();
            if(!branch->isHidden()){
                if(!concealed.contains(branch))concealed.append(branch);
                branch->hide();
            }
        }
    }
    void poll(){
        if(!externalScreen()){
            mode.clear();release();socket.abort();return;
        }
        if(response.isValid() && response.elapsed()>5000){
            response.invalidate();mode.clear();release();socket.abort();
        }
        if(socket.state()==QLocalSocket::UnconnectedState){
            response.start();socket.connectToServer("/run/k4-world/world.sock");
        }else if(socket.state()==QLocalSocket::ConnectedState && !socket.bytesToWrite())
            socket.write("{\"op\":\"display\",\"watch\":true}\n");
    }
public:
    explicit MonitorController(QObject *parent):QObject(parent){
        connect(&socket,&QLocalSocket::connected,this,[this]{poll();});
        connect(&socket,&QLocalSocket::disconnected,this,[this]{
            mode.clear();release();response.invalidate();
            if(!tick.isActive() && !QCoreApplication::closingDown())tick.start(1000);
        });
        connect(&socket,&QLocalSocket::readyRead,this,[this]{
            while(socket.canReadLine()){
                auto data=QJsonDocument::fromJson(socket.readLine()).object();
                mode=idle.current(data["external"].toString("K4"),data["delay"].toInt());
                if(data["parked"].toBool()){tick.stop();response.invalidate();}
                else response.restart();
                apply();
                if(grid)grid->receive(data);
            }
        });
        qApp->installEventFilter(this);
        connect(qApp,&QGuiApplication::screenRemoved,this,[this](QScreen*){idle.reset();release();});
        connect(qApp,&QCoreApplication::aboutToQuit,this,[this]{tick.stop();release();});
        connect(&tick,&QTimer::timeout,this,[this]{poll();});
        tick.start(1000);
    }
    ~MonitorController()override{
        if(qApp)qApp->removeEventFilter(this);
        socket.disconnect(this);release();
        if(resolution.state()!=QProcess::NotRunning)resolution.waitForFinished(3000);
    }
};
}
