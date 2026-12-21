"""Two additional offline or loopback exercises for each installed XRT package."""

import re


# Only reviewed programs with deterministic text output belong here.
PRACTICE = {
    "xacme": (
        ("settings", "区分单次请求和整个签发流程的超时，检查新配置中的目录地址。",
         "30000 120000\ntrue"),
        ("cert_origin", "在临时目录保存两份演示文本，比较记录签发来源前后的查询结果。",
         "unknown\nnew chain\nhttps://ca.example.test/directory"),
    ),
    "xcron": (
        ("seconds", "用六字段规则检查第 15 秒的整点和紧接着的一毫秒。",
         "true\nfalse"),
        ("reset_cursor", "重设同一个游标，从上次命中之后继续搜索下一次触发时间。",
         "60000\n120000"),
    ),
    "xhttp": (
        ("inspect_url", "区分 HTTPS 的默认端口、相对路径和格式错误的地址。",
         "https 443\nrelative false\ninvalid false"),
        ("text_body", "在内存中构建请求正文，查看包含中文的正文占用多少字节。",
         "body bytes 15"),
    ),
    "xhttp-client": (
        ("post_over_loopback", "向本机监听器提交一段二进制正文，确认服务端接收成功。",
         "accepted 202"),
        ("inspect_before_take", "先借用响应读取状态和格式字段，再从异步结果中取走响应。",
         "status 200 format csv"),
    ),
    "xhttp-policy": (
        ("remember_a_cookie", "为示例商店保存主题偏好，查看下次请求应携带哪些 Cookie。",
         "theme=dark"),
        ("choose_retry_delay", "用起始间隔和上限计算第 4 次尝试前的等待毫秒数。",
         "800"),
    ),
    "xhttp-server": (
        ("route_index", "查询书籍路由，观察静态路径优先匹配和 HEAD 回退到 GET 的结果。",
         "GET /books/latest 11"),
        ("inspect_failure", "在本机给 3 字节请求设置 2 字节上限，对照 413 响应和服务端错误域。",
         "413 xrt.http.server 1"),
    ),
    "ximap": (
        ("reply_line", "拆开一行带标签的回复，读取标签长度和正文范围。",
         "2 6 4"),
        ("message_count", "从未标记的数字响应中提取邮件数量。",
         "23"),
    ),
    "xjwt": (
        ("check_time_window", "用两个相邻时间点确认令牌何时过期，无需等待系统时钟。",
         "valid at 1059, expired at 1060"),
        ("read_claim_into_buffer", "把主题字段写入固定缓冲区，检查不存在的部门字段。",
         "department absent"),
    ),
    "xllm": (
        ("text_part", "向消息追加两个文本片段，观察复制以后修改原片段的效果。",
         "first second"),
        ("file_part", "存入带零字节的文件内容，清除消息片段后检查已读出的数据长度。",
         "1 3\n0 3"),
    ),
    "xllm-session": (
        ("no_driver", "在没有模型驱动的会话里发送问题，查看失败后留下的历史记录。",
         "false\ntrue 1\n你好"),
        ("first_turn", "建立第一轮对话，读取轮次、历史条数和最后一条消息的序号。",
         "1 2 2"),
    ),
    "xmail": (
        ("read_message", "从重复头字段中读取指定值，再解码含有零字节的正文。",
         "decoded bytes 4"),
        ("read_tree", "遍历 MIME 结构，查看解码后的字节总数。",
         "decoded bytes 10"),
    ),
    "xmqtt": (
        ("decode_a_publish5", "解析 MQTT 5 发布报文，定位负载并读取第一项属性。",
         "9 8 1\n1"),
        ("compat_publish", "用兼容接口构造发布帧，保留二进制负载并生成确认报文。",
         "meter/7 0100ff\n4002002a"),
    ),
    "xoauth2": (
        ("reset_client", "重设客户端并切换提供方，在本地检查授权地址。",
         "Client reset and configured for a new provider"),
        ("wechat_profile", "用本地模拟响应读取微信资料中的昵称，无需登录。",
         "Local"),
    ),
    "xpop3": (
        ("reply_line", "从服务器回复中取出正文的字节偏移和长度。",
         "4 5"),
        ("command_line", "为第 2 封邮件构造 LIST 命令，观察参数前的空格。",
         "LIST 2"),
    ),
    "xredis": (
        ("binary_set", "把二进制值编码成 SET 请求并查看写入长度。",
         "SET 31"),
        ("cluster_tags", "比较两个带相同标签的键和按完整键名计算的集群槽位。",
         "profile 15880 orders 15880\nwhole key 976"),
    ),
    "xrpc": (
        ("encode_requests", "将调用和通知编入同一批消息，再读取通知的方法名。",
         "messages 2\nnotification \"log\""),
        ("id_keys", "比较不同写法的数字标识和字符串标识，观察转义对比较的影响。",
         "equal numbers true\nsame as text false\nescaped text true"),
    ),
    "xrudp": (
        ("fill_gap", "先收到尾部数据，再补齐缺口，观察流何时可以顺序读取。",
         "charged and stored 6 3\nready false\nadditional credit 0\nin order true\nclean EOF true"),
        ("ack_commit", "先查询确认事件所需容量，再提交确认并读取标签和字节数。",
         "events needed 1\ntag 42\nbytes acknowledged 120"),
    ),
    "xsmtp": (
        ("capabilities", "合并服务器声明的 SIZE 限制，检查未知扩展是否会改变它。",
         "4096"),
        ("command_line", "在内存中生成 EHLO 命令，确认行尾包含回车和换行。",
         "EHLO example.org"),
    ),
    "xssh": (
        ("pty_size", "从本地终端请求记录中读出列数、行数和像素尺寸。",
         "7 true 5\n80 24 640 480"),
        ("pty_modes", "逐项读取终端模式及其数值，遇到结束标记时停止。",
         "53 1\n128 38400"),
    ),
    "xtp": (
        ("table", "用返回码区分表中值为空和键不存在两种情况。",
         "true 0\ntrue"),
        ("batch", "一次提交两条通知，对照令牌数量、帧数和输出长度。",
         "2 2 68"),
    ),
    "xwork": (
        ("agent_defaults", "读取可管理的任务数、工具并行上限和命令超时毫秒数。",
         "8 4 120000"),
        ("tool_text", "保存工具的文本输出，重置结果槽并检查新内容的长度。",
         "查到两条 0"),
    ),
    "xws": (
        ("configure_compressed_connection", "为连接配置压缩窗口，查看窗口位数和消息大小限制。",
         "deflate 12 65536"),
        ("send_ping", "在本机连接上发送 Ping，等发送完成后从另一端检查控制帧。",
         "ping received"),
    ),
    "xws-client": (
        ("connect_with_future", "等待本机握手的异步结果并取出连接，检查 101 响应。",
         "101 ready"),
        ("send_fragments", "分两段发送一条文本消息，在另一端还原完整文本。",
         "hello, WebSocket"),
    ),
    "xws-group": (
        ("broadcast_over_loopback", "向两名本机成员广播消息，查看已完成的成员数。",
         "2 ready"),
        ("broadcast_immutable", "让两个接收方共享同一份不可变消息，检查广播结果。",
         "2 shared"),
    ),
    "xws-server": (
        ("select_deflate_window", "解析升级请求，把服务端压缩窗口限制为 12 位。",
         "13 12"),
        ("add_upgrade_headers", "在本机完成协议升级，从 101 响应读回应用设置的请求标识。",
         "101 demo-42"),
    ),
}


def exercises(name, starter):
    """Validate before using stems in commands, reports or relative paths."""
    rows = PRACTICE.get(name, ())
    used = {starter}
    if len(rows) != 2:
        raise ValueError(f"expected two practice programs for {name}")
    for stem, description, expected in rows:
        if stem in used or not re.fullmatch("[a-z][a-z0-9_]*", stem):
            raise ValueError(f"invalid or repeated practice program for {name}: {stem}")
        if not description.strip() or not expected or expected.strip() != expected:
            raise ValueError(f"missing exercise description or output for {name}/{stem}")
        used.add(stem)
    return rows
