#include <QGenericPlugin>
#include <QPointer>
#include "fnapp.h"
#include "fnbutton.h"
#include "monitor.h"

class WorldPlugin final : public QGenericPlugin, public K4FnApp {
    Q_OBJECT
    Q_INTERFACES(K4FnApp)
    Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "world.json")
    QPointer<wspr::WorldPanel> panel;
    QPointer<wspr::MainGrid> grid;
    QPointer<QWidget> host;
    wspr::DisplayTimer idle;
    QTimer timer;
    QLocalSocket socket;
    QElapsedTimer response;
    bool automatic=false;
    void open(bool fromIdle) {
        if(!host)return;
        if(grid)grid->hide();
        if(!panel)panel=new wspr::WorldPanel(host);
        automatic=fromIdle;
        panel->present(fromIdle);
        if(!fromIdle)idle.reset();
    }
    void dismiss(){
        if(grid)grid->hide();
        if(automatic && panel)panel->hide();
        automatic=false;
    }
    void apply(const QJsonObject &data){
        if(automatic && panel && !panel->isVisible()){automatic=false;idle.reset();}
        auto mode=idle.current(data["main"].toString("K4"),data["delay"].toInt());
        if(mode=="K4"){dismiss();return;}
        if(!host){
            for(auto w:qApp->allWidgets())
                if(w->inherits("OglRxPan") && w->window()->size()==QSize(1024,600)){
                    host=w->window();break;
                }
        }
        if(!host || !host->isVisible() || qApp->activeModalWidget())return;
        if(panel && panel->isVisible() && !automatic)return;
        if(mode=="WSPR"){
            if(automatic)dismiss();
            if(!grid)grid=new wspr::MainGrid(host);
            grid->present(data);
        }else if(mode=="WorldView" && (!panel || !panel->isVisible()))open(true);
    }
    void poll(){
        if(response.isValid() && response.elapsed()>5000){
            response.invalidate();dismiss();socket.abort();
        }
        if(socket.state()==QLocalSocket::UnconnectedState){
            response.start();socket.connectToServer("/run/k4-world/world.sock");
        }else if(socket.state()==QLocalSocket::ConnectedState && !socket.bytesToWrite())
            socket.write("{\"op\":\"display\",\"screen\":\"main\",\"watch\":true}\n");
    }
    bool eventFilter(QObject *watched,QEvent *event) override {
        if(event->type()==QEvent::Move && watched==host && panel && panel->isVisible())
            panel->move(host->mapToGlobal(QPoint()));
        switch(event->type()) {
        case QEvent::MouseButtonPress: case QEvent::TouchBegin:
        case QEvent::KeyPress: case QEvent::Wheel:
            if(automatic && panel && panel->isVisible() && event->type()!=QEvent::KeyPress)return false;
            if(grid && grid->isVisible() && event->type()==QEvent::Wheel)return false;
            idle.reset();
            if(grid && grid->isVisible()){
                grid->hide();return true;
            }
            if(automatic && panel && panel->isVisible()) {
                automatic=false;
                panel->hide();
                return true;
            }
            break;
        default: break;
        }
        return false;
    }
public:
    WorldPlugin(){
        if(!qApp)return;
        if(qApp->arguments().contains("PAN")){new wspr::MonitorController(this);return;}
        qApp->installEventFilter(this);
        connect(&socket,&QLocalSocket::connected,this,[this]{poll();});
        connect(&socket,&QLocalSocket::disconnected,this,[this]{
            dismiss();idle.reset();response.invalidate();
            if(!timer.isActive())timer.start(1000);
        });
        connect(&socket,&QLocalSocket::readyRead,this,[this]{
            while(socket.canReadLine()){
                auto data=QJsonDocument::fromJson(socket.readLine()).object();
                if(data["parked"].toBool()){timer.stop();response.invalidate();}
                else response.restart();
                apply(data);
            }
        });
        connect(&timer,&QTimer::timeout,this,[this]{poll();});
        timer.start(1000);
    }
    ~WorldPlugin()override{socket.disconnect(this);if(qApp)qApp->removeEventFilter(this);}
    QObject *create(const QString &,const QString &) override {return nullptr;}
    QWidget *createButton(QWidget *fn,QWidget *row,QWidget *key,int) override {
        if(qApp->arguments().contains("PAN")) return nullptr;
        host=fn->window();
        if(!panel){panel=new wspr::WorldPanel(host);panel->hide();}
        auto b=new wspr::ActionButton("WorldView",key,row);
        connect(b,&QPushButton::clicked,this,[this]{open(false);});
        return b;
    }
};
#include "world.moc"
