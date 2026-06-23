#pragma once

#include <filesystem>

using namespace std;

class QueryController;

// HttpServer 是本项目的轻量 HTTP 服务层。
// 它不负责数据库业务，只负责接收浏览器请求并分发到对应 Controller。
// 也就是说：
// 浏览器 -> HttpServer -> QueryController -> MySQLModel -> MySQL
// HttpServer 只站在最前面收发 HTTP 数据。
class HttpServer {
   public:
    // port：监听端口。
    // root_dir：项目根目录，用于读取 views/index.html 和 static 文件。
    // controller：业务控制器，用于处理 /api/schema 和 /api/query。
    //
    // 构造函数只是保存这些参数，并不会立刻启动服务器。
    // 真正开始监听端口是在 run() 里。
    HttpServer(int port, const filesystem::path &root_dir, const QueryController &controller);

    // 启动服务。成功后会一直循环等待浏览器请求。
    // 返回 int 是为了和 main() 的返回值对应：
    // 0 表示正常，1 表示启动 socket、绑定端口等失败。
    int run() const;

   private:
    // 浏览器访问端口，本项目固定为 16487。
    int port_;

    // 项目根目录。
    // 例如 root_dir_ / "views" / "index.html" 就能找到主页面。
    filesystem::path root_dir_;

    // Controller 引用。
    // HttpServer 不自己处理 SQL，而是把 API 请求交给 controller_。
    const QueryController &controller_;
};
