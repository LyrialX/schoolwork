#pragma once

#include "common/Utils.h"

#include <vector>

using namespace std;

// Model 层类。
// 它把数据库操作封装起来，Controller 不需要知道 MySQL C API 的细节。
// 在 MVC 里，Model 负责“数据从哪里来、怎样读写数据”。
// 本项目的数据来源就是本机 3306 端口上的 MySQL university 数据库。
class MySQLModel {
   public:
    // 执行任意 SQL。
    // expect_result=true 表示这条 SQL 会返回查询结果，例如 SELECT。
    // expect_result=false 表示这条 SQL 是 INSERT/UPDATE/DELETE 等更新语句。
    //
    // 为什么需要 expect_result：
    // MySQL C API 对“查询语句”和“更新语句”的后续处理不同。
    // SELECT 后面要调用 mysql_store_result/mysql_fetch_row 读取表格；
    // UPDATE/DELETE 后面通常没有表格，只能读取 affected_rows。
    // 所以 Controller 会先判断 SQL 类型，再把这个布尔值传进来。
    QueryResult execute(const string &sql, bool expect_result) const;

    // 读取 university 数据库的表结构，供页面右侧 schema 面板展示。
    // 它实际查询的是 MySQL 自带的 information_schema.columns 系统表。
    vector<TableInfo> get_schema() const;
};
