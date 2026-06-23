#include "controllers/QueryController.h"

#include "common/Utils.h"

#include <chrono>
#include <sstream>

using namespace std;

// 构造 Controller 时注入 Model，这样 Controller 就能调用数据库访问层。
// 参数是 const 引用，表示 Controller 只使用这个 Model，不修改它，也不复制它。
QueryController::QueryController(const MySQLModel &model) : model_(model) {}

string QueryController::schema_json() const {
    // schema_json 对应浏览器的 GET /api/schema 请求。
    // 页面右侧“University 表结构”区域会调用这个接口。
    try {
        // 从 Model 层读取数据库表结构。
        auto tables = model_.get_schema();

        // 手动拼接 JSON，返回给前端右侧 schema 面板。
        // 这里没有引入第三方 JSON 库，是为了让项目依赖更少，课程作业更容易编译。
        // 拼接 JSON 时，所有来自数据库的字符串都要经过 json_escape。
        ostringstream out;
        out << "{\"ok\":true,\"tables\":[";
        for (size_t i = 0; i < tables.size(); ++i) {
            if (i) {
                // JSON 数组元素之间用逗号分隔，第一个元素前面不能加逗号。
                out << ",";
            }
            out << "{\"name\":\"" << json_escape(tables[i].name) << "\",\"columns\":[";
            for (size_t c = 0; c < tables[i].columns.size(); ++c) {
                if (c) {
                    out << ",";
                }
                out << "\"" << json_escape(tables[i].columns[c]) << "\"";
            }
            out << "]}";
        }
        out << "]}";
        return out.str();
    } catch (const exception &ex) {
        // 出错时也返回 JSON，前端可以统一处理。
        // 例如 MySQL 容器没启动，前端会拿到 ok=false 和 error 信息。
        return "{\"ok\":false,\"error\":\"" + json_escape(ex.what()) + "\"}";
    }
}

string QueryController::query_json(const string &request_body) const {
    // query_json 对应浏览器的 POST /api/query 请求。
    // request_body 是浏览器 fetch 提交上来的 JSON 字符串。

    // 从浏览器 POST 的 JSON 请求体中取出 SQL 和 confirmed。
    // confirmed 表示用户是否已经确认执行危险 SQL。
    // 第一次点击执行时 confirmed=false；如果弹窗确认后再次提交，confirmed=true。
    string sql = trim(first_json_string_value(request_body, "sql"));
    bool confirmed = json_bool_value(request_body, "confirmed");

    if (sql.empty()) {
        // 空 SQL 没有执行意义，直接返回错误，不调用数据库。
        return "{\"ok\":false,\"error\":\"SQL 不能为空。\"}";
    }

    // 如果 SQL 可能修改数据库，而且前端还没有确认，就先要求前端弹确认框。
    // 注意：真正的确认弹窗在浏览器端 app.js 里完成；
    // 后端这里只返回 requiresConfirmation=true，告诉前端“需要问用户一次”。
    if (needs_confirmation(sql) && !confirmed) {
        return "{\"ok\":false,\"requiresConfirmation\":true,"
               "\"message\":\"检测到该 SQL 可能会修改或删除本地 MySQL 数据库内容，是否继续执行？\"}";
    }

    // 记录执行耗时，返回给前端显示。
    // steady_clock 适合测量时间间隔，不受系统时间被手动修改的影响。
    auto start = chrono::steady_clock::now();

    // is_result_query(sql) 会判断这条 SQL 是否应该返回表格结果。
    // true：Model 会读取 SELECT 结果集；
    // false：Model 会返回 affected_rows。
    QueryResult result = model_.execute(sql, is_result_query(sql));
    auto end = chrono::steady_clock::now();

    // duration<double, milli> 表示把耗时换算成毫秒，double 类型。
    auto elapsed = chrono::duration<double, milli>(end - start).count();

    if (result.exit_code != 0) {
        // SQL 语法错误、连接失败等情况会进入这里。
        // raw_output 保存的是 MySQLModel 从 mysql_error 取到的错误文本。
        return "{\"ok\":false,\"error\":\"" + json_escape(result.raw_output) + "\"}";
    }

    // 正常执行时，把结果和耗时一起返回。
    // 前端收到的整体结构大致是：
    // {
    //   "ok": true,
    //   "elapsedMs": 3,
    //   "result": {"columns": [...], "rows": [...]}
    // }
    ostringstream out;
    out << "{\"ok\":true,\"elapsedMs\":" << static_cast<int>(elapsed) << ",\"result\":"
        << result_to_json(result) << "}";
    return out.str();
}

string QueryController::result_to_json(const QueryResult &result) const {
    // JSON 格式：
    // {
    //   "columns": ["列1", "列2"],
    //   "rows": [["第1行列1", "第1行列2"], ["第2行列1", "第2行列2"]]
    // }
    ostringstream out;
    out << "{\"columns\":[";

    // 输出 columns 数组。
    for (size_t i = 0; i < result.columns.size(); ++i) {
        if (i) {
            out << ",";
        }
        out << "\"" << json_escape(result.columns[i]) << "\"";
    }
    out << "],\"rows\":[";

    // 输出 rows 二维数组。
    // 每一行是一个 JSON 数组，每个单元格都按字符串输出。
    for (size_t r = 0; r < result.rows.size(); ++r) {
        if (r) {
            out << ",";
        }
        out << "[";
        for (size_t c = 0; c < result.rows[r].size(); ++c) {
            if (c) {
                out << ",";
            }
            // 单元格内容可能来自数据库，必须转义后再放进 JSON。
            out << "\"" << json_escape(result.rows[r][c]) << "\"";
        }
        out << "]";
    }
    out << "]}";
    return out.str();
}
