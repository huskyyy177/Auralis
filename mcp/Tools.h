#pragma once
#include <QtCore>

namespace auralis_mcp {
using Object=QJsonObject;
using Array=QJsonArray;
const Array &tools();
QString configuration(const QString &command,bool toml,bool standalone);
QString validate(const QString &tool,const Object &arguments);
QString pipeName(const QString &session={});
inline constexpr int requestLimit=1024*1024;
inline constexpr int replyLimit=6*1024*1024;
}
