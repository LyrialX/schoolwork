// app.js 是浏览器端的交互代码，属于 MVC 中的 View 层。
// 它不直接连接数据库，也不执行 SQL。
// 它只做三件事：
// 1. 从页面文本框读取用户输入的 SQL；
// 2. 使用 fetch 调用 C++ 后端提供的 API；
// 3. 把后端返回的 JSON 渲染成页面上的表格或提示信息。

// 下面这些 querySelector 是把 HTML 中的元素取出来，保存成变量。
// 之后 JS 就可以修改这些元素的内容、绑定点击事件。
const sqlInput = document.querySelector("#sql");
const runButton = document.querySelector("#run");
const clearButton = document.querySelector("#clear");
const schemaRefresh = document.querySelector("#schemaRefresh");
const message = document.querySelector("#message");
const result = document.querySelector("#result");
const schemaBox = document.querySelector("#schemaBox");
const runtime = document.querySelector("#runtime");

// 把数据库返回的内容转义后再放进 HTML，避免特殊字符破坏页面结构。
// 例如数据库字段里如果有 <script>，不能直接 innerHTML 输出，
// 否则浏览器会把它当 HTML/脚本解释。这里统一转成普通文本显示。
function escapeHtml(value) {
  // value ?? "" 的意思是：如果 value 是 null 或 undefined，就当成空字符串。
  return String(value ?? "")
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;")
    .replaceAll('"', "&quot;")
    .replaceAll("'", "&#039;");
}

// 显示操作提示。type 控制提示颜色，例如 error/success。
function showMessage(text, type = "") {
  // className 会影响 CSS 样式：
  // message error 显示红色，message success 显示绿色，message 显示普通灰色。
  message.className = `message ${type}`;

  // textContent 会把内容当普通文本，不会当 HTML 解析，更安全。
  message.textContent = text;
}

// 把后端返回的 columns + rows 渲染成 HTML 表格。
function renderTable(payload) {
  // 如果没有列名，说明这不是 SELECT 结果。
  // 例如 DELETE/UPDATE 执行成功后，后端会返回 affected_rows。
  if (!payload.columns || payload.columns.length === 0) {
    return `<div class="muted">${escapeHtml(payload.message || "执行成功。")}</div>`;
  }

  // 表头：columns 数组里的每个列名变成一个 <th>。
  const head = payload.columns.map(col => `<th>${escapeHtml(col)}</th>`).join("");

  // 表体：rows 是二维数组，每个 row 变成一行 <tr>，每个 cell 变成一个 <td>。
  const rows = payload.rows.map(row => {
    return `<tr>${row.map(cell => `<td>${escapeHtml(cell)}</td>`).join("")}</tr>`;
  }).join("");

  // table-wrap 用来在结果列很多时提供横向滚动条。
  return `<div class="table-wrap"><table><thead><tr>${head}</tr></thead><tbody>${rows}</tbody></table></div>`;
}

// 执行 SQL。
// confirmed=false 表示第一次提交；如果后端发现危险 SQL，会要求前端确认。
async function runSql(confirmed = false) {
  // 读取文本框中的 SQL，并去掉首尾空白。
  const sql = sqlInput.value.trim();
  if (!sql) {
    showMessage("请输入 SQL。", "error");
    return;
  }

  // 给用户一个即时反馈，说明请求已经开始。
  runtime.textContent = "执行中...";
  showMessage("正在提交到 C++ 服务。");
  try {
    // fetch("/api/query") 会请求当前网站同源路径。
    // 因为页面本身来自 http://127.0.0.1:16487/，
    // 所以这里实际请求的是 http://127.0.0.1:16487/api/query。
    const response = await fetch("/api/query", {
      method: "POST",
      headers: {"Content-Type": "application/json"},

      // 把 SQL 和 confirmed 组成 JSON 发送给 C++ 后端。
      // 后端 QueryController::query_json 会解析这两个字段。
      body: JSON.stringify({sql, confirmed})
    });

    // 后端返回的是 JSON 字符串，这里解析成 JS 对象。
    const data = await response.json();

    // 后端要求确认时，前端弹出浏览器原生确认框。
    if (data.requiresConfirmation) {
      // 用户点击“确定”后，再次调用 runSql(true)。
      // 第二次请求会带 confirmed=true，后端才会真正执行危险 SQL。
      if (confirm(data.message)) {
        await runSql(true);
      } else {
        // 用户点击“取消”，不再请求后端执行，数据库不会修改。
        runtime.textContent = "已取消";
        showMessage("用户取消执行，数据库未修改。");
      }
      return;
    }

    // 后端返回 ok=false 表示 SQL 错误、连接错误等。
    if (!data.ok) {
      runtime.textContent = "执行失败";

      // 清空旧结果，避免用户误以为旧表格是本次查询结果。
      result.innerHTML = "";
      showMessage(data.error || "执行失败。", "error");
      return;
    }

    // 成功后渲染结果表格。
    // data.result 的结构来自 Controller::result_to_json。
    result.innerHTML = renderTable(data.result);
    runtime.textContent = `完成，${data.elapsedMs} ms`;
    showMessage(`返回 ${data.result.rows.length} 行，耗时 ${data.elapsedMs} ms。`, "success");
  } catch (error) {
    // fetch 本身失败会进入这里，例如 C++ 服务没启动、端口不对、网络错误。
    runtime.textContent = "请求失败";
    showMessage(error.message, "error");
  }
}

// 读取数据库表结构，填充右侧 schema 面板。
async function loadSchema() {
  // 先显示加载中，避免用户看到空白区域。
  schemaBox.textContent = "正在加载...";
  try {
    // GET /api/schema 会由 C++ HttpServer 转发给 QueryController::schema_json。
    const response = await fetch("/api/schema");
    const data = await response.json();
    if (!data.ok) {
      // 如果后端读取 schema 失败，直接显示错误信息。
      schemaBox.innerHTML = `<span class="message error">${escapeHtml(data.error)}</span>`;
      return;
    }

    // 每张表用 details 展示，字段信息放在 code 中。
    // details/summary 是浏览器自带的折叠面板标签，不需要额外 JS。
    schemaBox.innerHTML = data.tables.map(table => {
      return `<details open><summary>${escapeHtml(table.name)}</summary><code>${escapeHtml(table.columns.join("\n"))}</code></details>`;
    }).join("");
  } catch (error) {
    // 这里通常表示服务没启动或 /api/schema 请求失败。
    schemaBox.textContent = error.message;
  }
}

// 绑定页面按钮事件。
// 点击“执行 SQL”按钮时，第一次提交 confirmed=false。
runButton.addEventListener("click", () => runSql(false));

// 点击“清空结果”只清空页面，不修改数据库。
clearButton.addEventListener("click", () => {
  result.innerHTML = "";
  runtime.textContent = "准备就绪";
  showMessage("结果已清空。");
});

// 点击“刷新表结构”时重新调用 /api/schema。
schemaRefresh.addEventListener("click", loadSchema);

// 点击示例 SQL 按钮时，把 data-sql 写入文本框。
document.querySelectorAll("[data-sql]").forEach(button => {
  button.addEventListener("click", () => {
    // button.dataset.sql 对应 HTML 中的 data-sql="..." 属性。
    sqlInput.value = button.dataset.sql;
    sqlInput.focus();
  });
});

// Ctrl + Enter 快捷执行 SQL。
sqlInput.addEventListener("keydown", event => {
  // event.ctrlKey 表示 Ctrl 键是否按下。
  // event.key === "Enter" 表示当前按下的是回车。
  if (event.ctrlKey && event.key === "Enter") {
    runSql(false);
  }
});

// 页面打开后自动加载表结构。
// 这样用户一进入系统，就能看到 University 数据库有哪些表。
loadSchema();
