#pragma once
#include "spotmap.h"

namespace wspr {
inline QStringList decodeTitles(){
    return {"UTC","dB","DT","Freq","Drift","Call","Grid","dBm","km"};
}
inline QString decodeCell(const QJsonArray &row,int column,const QString &grid){
    if(row.size()<9)return {};
    if(column==8){
        QPointF a,b;
        if(location(grid,a) && location(row[7].toString(),b))
            return QString::number(qRound(angle(a,b)*6371));
        return {};
    }
    auto value=row.at(column+1);
    if(column==3 || column==2)return QString::number(value.toDouble(),'f',column==3?6:1);
    return value.toVariant().toString();
}
}
