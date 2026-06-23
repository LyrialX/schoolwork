#include "controllers/QueryController.h"
#include "http/HttpServer.h"
#include "models/MySQLModel.h"

#include <filesystem>
#include <string>

using namespace std;

// app.cpp 是整个程序的入口文件。
// 它本身不处理 SQL、不解析 HTTP、不连接数据库，只负责把 MVC 几层对象创建出来。
// 可以把这里理解成“装配中心”：
// 1. 创建 Model，准备数据库访问能力；
// 2. 创建 Controller，准备业务处理能力；
// 3. 创建 HttpServer，准备浏览器访问入口；
// 4. 调用 run()，让服务开始监听端口。
int main() {
    // 浏览器访问的端口号。
    // 之前提到的 164870 不能使用，因为 TCP/UDP 端口范围是 1 到 65535。
    // 这里按你的要求改成接近的合法端口 16487，并且写死，不再从命令行读取。
    int port = 16487;

    // Model 层：负责直接连接 MySQL，并执行 SQL。
    // Controller 不直接使用 mysql_init/mysql_query 这些底层 API，
    // 而是统一通过 model.execute() 或 model.get_schema() 访问数据库。
    MySQLModel model;

    // Controller 层：负责处理浏览器发来的查询请求，再调用 Model。
    // 这里把 model 传给 controller，意思是：
    // Controller 收到 /api/query 请求后，可以借助这个 Model 去执行 SQL。
    QueryController controller(model);

    // HTTP 服务层：负责监听端口、接收浏览器请求、分发给 Controller。
    // filesystem::current_path() 表示从当前运行目录读取 views 和 static 文件夹。
    // 所以运行程序时需要站在 chapter5_cpp_mysql 目录下运行 exe，
    // 这样它才能找到 views/index.html、static/app.js、static/style.css。
    HttpServer server(port, filesystem::current_path(), controller);

    // run() 会进入服务器循环，持续等待浏览器请求。
    // 正常情况下程序会一直停在 run() 内部，直到手动关闭命令行窗口或结束进程。
    // return 的值会作为程序退出码，0 表示正常，非 0 表示启动失败等错误。
    return server.run();
}
