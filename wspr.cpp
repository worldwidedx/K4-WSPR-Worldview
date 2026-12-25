#include <QGenericPlugin>
#include <QPointer>
#include "fnapp.h"
#include "wsprkey.h"
#include "live.h"

class WsprPlugin final : public QGenericPlugin, public K4FnApp {
    Q_OBJECT
    Q_INTERFACES(K4FnApp)
    Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "wspr.json")
    QPointer<wspr::Live> panel;
    QString worldPath() const {
        const QString path="/opt/k4-world/plugins/generic/libk4world.so";
        for(QString part=path;part!="/";part=QFileInfo(part).path()){
            QFileInfo info(part);
            if(info.isSymLink() || info.ownerId()!=0 || info.permissions().testFlag(QFile::WriteGroup) ||
               info.permissions().testFlag(QFile::WriteOther) || (part==path?!info.isFile():!info.isDir())){
                qWarning("WorldView plugin path unavailable");
                return {};
            }
        }
        return path;
    }
public:
    WsprPlugin(){
        // Start both idle timers even if the operator never opens Fn.
        if(qApp)
            QTimer::singleShot(0,this,[this]{
                auto path=worldPath();
                if(!path.isEmpty())(new QPluginLoader(path,this))->instance();
            });
    }
    QObject *create(const QString &, const QString &) override { return nullptr; }
    QWidget *createButton(QWidget *fn, QWidget *row, QWidget *key, int slot) override {
        if (qApp->arguments().contains("PAN")) return nullptr;
        auto button = new wspr::WsprKey(key,row);
        button->openWspr=[this,fn]{
            if (!panel) panel = new wspr::Live(fn->window());
            panel->present();
        };
        const auto path=worldPath();
        if(!path.isEmpty())button->attachWorld(fn,row,key,slot,path);
        return button;
    }
};
#include "wspr.moc"
