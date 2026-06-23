# Chapter 5 C++ MySQL Web Demo

This directory contains a small C++ HTTP server for the University database homework.

The service listens on:

```text
http://127.0.0.1:16487/
```

Port `164870` is not valid because TCP ports must be in the range `1-65535`.

## Database

The server expects the MySQL Docker container created for this homework:

```text
container: db-homework-mysql
database: university
user: university_user
password: University_123456
```

## MVC Structure

```text
app.cpp                         Application entry point
http/HttpServer.*               HTTP server and route dispatch
controllers/QueryController.*   Controller layer for /api/schema and /api/query
models/MySQLModel.*             Model layer for MySQL access
views/index.html                View layer HTML
static/style.css                View layer styles
static/app.js                   View layer browser interaction
common/Utils.*                  Shared string, JSON, and SQL helpers
```

## Build

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;$env:PATH"
g++ -std=c++17 -O2 app.cpp common\Utils.cpp models\MySQLModel.cpp controllers\QueryController.cpp http\HttpServer.cpp -I. -lmariadb -lws2_32 -o university_mysql_server.exe
```

## Run

```powershell
$env:PATH = "C:\msys64\ucrt64\bin;$env:PATH"
.\university_mysql_server.exe
```

The browser page supports SQL queries, schema display, and a confirmation prompt for SQL that may modify data.
The Model layer connects to MySQL through the MariaDB/MySQL C API instead of calling the `mysql` command-line client.
