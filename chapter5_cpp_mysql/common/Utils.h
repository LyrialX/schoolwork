#pragma once

#include <filesystem>
#include <string>
#include <vector>

using namespace std;

// QueryResult 是 Model 层执行 SQL 后返回给 Controller 的统一结果格式。
// 设计这个结构体的目的，是让 Controller 不需要关心 MySQL C API 的原始类型。
// 无论底层用 mysql_fetch_row 读出多少行，最后都包装成 columns + rows。
struct QueryResult {
    // 查询结果的列名。
    // 例如执行 select ID, name from student;
    // columns 就是 ["ID", "name"]。
    vector<string> columns;

    // 查询结果的所有数据行。
    // 外层 vector 表示多行，内层 vector 表示一行里的多个单元格。
    // 例如两行两列的数据会保存成：
    // [
    //   ["00128", "Zhang"],
    //   ["12345", "Li"]
    // ]
    vector<vector<string>> rows;

    // 约定 0 表示执行成功，非 0 表示执行失败。
    // 这里不是操作系统进程退出码，而是我们项目内部给 Controller 判断用的状态。
    int exit_code = 0;

    // 出错时保存 MySQL 返回的错误信息。
    // 例如 SQL 语法错误、连接失败、表不存在等。
    // 成功时一般为空。
    string raw_output;
};

// TableInfo 用于描述一张表的结构，右侧“表结构”面板会用到。
struct TableInfo {
    // 表名，例如 student、course、takes。
    string name;

    // 字段描述列表。
    // 每一项是类似 "ID varchar(5) NOT NULL PRIMARY KEY" 这样的字符串。
    vector<string> columns;
};

// 字符串与 JSON 处理工具。
// 这些函数放在 common 里，是因为 Model、Controller、HttpServer 都可能用到。
string trim(string value);
string to_lower(string value);
string json_escape(const string &value);
string read_text_file(const filesystem::path &path);

// SQL 与请求体解析工具。
// remove_sql_comments：去掉 SQL 注释，防止注释里的关键字影响判断。
// first_json_string_value/json_bool_value：从本项目简单请求体中提取字段。
// needs_confirmation：判断是否需要浏览器弹确认框。
// is_result_query：判断这条 SQL 是否应该读取结果集。
string remove_sql_comments(const string &sql);
string first_json_string_value(const string &json, const string &key);

bool json_bool_value(const string &json, const string &key);
bool needs_confirmation(const string &sql);
bool is_result_query(const string &sql);

// MySQL 命令行版曾经用 TSV 输出；现在保留这个函数作为通用切分工具。
// 当前直连 MySQL C API 的主流程里没有用到它。
vector<string> split_tsv_line(const string &line);
