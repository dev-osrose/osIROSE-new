#include <string>
#include "connection.h"

using Core::ConnectionPool;

#if defined(ENABLE_MYSQL) || defined(ENABLE_MARIADB)
ConnectionPool<Core::Osirose> &Core::connectionPool = ConnectionPool<Core::Osirose>::getInstance();
#endif
