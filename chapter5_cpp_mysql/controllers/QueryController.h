#pragma once

#include "models/MySQLModel.h"

#include <string>

using namespace std;

// Controller 层类。
// 它接收 HttpServer 传来的请求数据，调用 Model 层，再组织成 JSON 返回。
// 在 MVC 里，Controller 的职责是“业务流程控制”：
// 1. 检查请求内容是否合法；
// 2. 判断危险 SQL 是否需要确认；
// 3. 调用 Model 执行真正的数据库操作；
// 4. 把结果转换成前端 View 层能理解的 JSON。
class QueryController {
   public:
    // 通过构造函数把 Model 传进来，这叫依赖注入。
    // 这样 Controller 不需要自己创建数据库对象，层次更清楚。
    explicit QueryController(const MySQLModel &model);

    // 处理 GET /api/schema。
    // 返回值是一段 JSON 字符串，里面包含所有表名和字段信息。
    string schema_json() const;

    // 处理 POST /api/query。
    // request_body 是浏览器提交的 JSON 文本，例如：
    // {"sql":"select * from student limit 10;","confirmed":false}
    string query_json(const string &request_body) const;

   private:
    // Controller 持有 Model 的引用，但不拥有 Model。
    // Model 在 app.cpp 中创建，生命周期覆盖整个服务器运行过程。
    // 用引用可以避免复制 Model 对象，也能体现 Controller 只是“使用”Model。
    const MySQLModel &model_;

    // 把 Model 返回的 QueryResult 转成前端容易使用的 JSON。
    // 前端 app.js 拿到这个 JSON 后，会根据 columns 和 rows 渲染 HTML 表格。
    string result_to_json(const QueryResult &result) const;
};
