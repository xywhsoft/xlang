# html5 2.2.0

用 [Lexbor 3.0.0](https://github.com/lexbor/lexbor/releases/tag/v3.0.0) 把 UTF-8 HTML 解析为 DOM。可以查找元素、读取纯文本和属性、编辑元素、文本、属性和 HTML 片段，再序列化为 HTML。解析过程不执行 JavaScript，也不加载外部资源。

## 提取链接

```xl
import html5

func main(...) as int
    auto doc = html5.Document("<ul><li><a href='/a'>茶 &amp; 水</a><li>面包</ul>")
    try
        for link in doc.queryAll("ul a[href]")
            println(link.text())
            println(link.attribute("href") ?? "")
        end
    finally
        doc.close()
    end
    return 0
end
```

结果为“茶 & 水”和“/a”。另见[单元素查询](examples/links.xl)和[修改及回读](test/dom.xl)。

## 编辑页面

[菜单范例](examples/menu.xl)替换标题、移除占位项，再从数据创建列表。每次编辑后都可以查询新结构或用 `doc.html()` 输出整个页面。

- `element.setText(value)` 用普通文本替换全部子节点。空字符串会清空内容。`appendText(value)` 保留已有内容并在末尾追加文本。每次最多写入 1 MiB，不接受 NUL。输入无需预先转义。例如把 `茶 & 水` 写入 li，序列化后得到 `茶 &amp; 水`。
- `element.appendElement(name)` 在末尾创建并返回子元素。标签名最多 128 字节，以英文字母开头，后续可含英文字母、数字和连字符，统一转为小写。
- `element.appendChild(child)` 将同一文档的已有元素移至末尾，保留子树和属性。若跨文档或会形成环，操作抛出 `ValueError`，原位置不变。`element.remove()` 把元素从父节点移除，首次成功返回 true，已脱离父节点时返回 false。
- 移除元素或替换文本后，原来的元素引用仍可读取、修改和重新挂接。脱离的子树仍占用文档内存，直到文档释放。处理大量独立页面时请及时调用 `close()`。见[引用与异常测试](test/edits.xl)。
- 这些接口用于普通 HTML 内容。不能创建、移动或删除 html、head、body、frameset 或外来命名空间的元素。空元素、html、frameset、template、script、style、iframe、xmp、noembed、noframes、plaintext 和 noscript 不可作为编辑目标容器。title 和 textarea 只接受文本。调用方仍需确保 HTML 嵌套合法，否则重新解析时结构可能改变。

## 插入片段和复制元素

[菜单表格范例](examples/catalog.xl)复用另一个文档中的行模板。模板只需解析一次，复制后可以分别修改各行的文本。

```xl
import html5

auto doc = html5.Document("<table></table>")
try
    auto table = doc.queryAll("table")[0]
    table.setInnerHTML("<tr><td>红茶<td>在售")
    table.insertAdjacentHTML("afterbegin","<caption>菜单</caption>")
    auto body = table.queryAll("tbody")[0]
    auto row = body.appendCopy(body.children()[0])
    row.children()[0].setText("水 & 果汁")
    println(table.outerHTML())
finally
    doc.close()
end
```

- `setInnerHTML(html)` 以当前元素为上下文解析片段，再替换全部子节点。给 table 写入 tr 时会按 HTML 表格规则补齐 tbody。传入空字符串清空内容，旧元素引用仍可访问和重新挂接。
- `insertAdjacentHTML(position, html)` 接受四个位置名，忽略英文字母大小写。beforebegin 和 afterend 在当前元素前、后插入同级节点，需要已有的父元素。afterbegin 和 beforeend 在当前元素内部的开头、末尾插入。按照实际父容器解析，保留片段内多段文字、注释和元素的次序。
- 两个方法每次最多接收 1 MiB 的 UTF-8 片段，不接受 NUL，目标容器沿用前述子元素编辑限制。片段按 HTML 语法解释，可能包含脚本、事件属性和外来元素。仅对可信内容使用。普通字段值应使用 `setText` 或 `appendText`。
- `element.clone(deep=true)` 在同一文档内创建尚未挂接的副本。`parent.appendCopy(source, deep=true)` 复制到 parent 所属的文档并追加，返回新元素，源元素仍在原处。目标文档保持打开时，关闭另一个来源文档不影响副本。浅复制保留属性，省略所有子节点。复制不会调整 id。
- 不能复制 html、head、body、frameset 或外来命名空间的根元素。深复制遇到 template 会抛出 `ValueError`，因为模板内容位于独立的片段中。另见[插入和替换测试](test/fragments.xl)与[跨文档复制测试](test/copies.xl)。

## 文档和元素

- `Document(html)` 接受最多 8 MiB 的 UTF-8 HTML，不接受 NUL。解析器会补齐省略的元素、修复部分错误嵌套并解码字符引用。例如输入只有 table、tr 和 td 时，实际 DOM 通常还会有 tbody。
- 文档和元素都提供 `query(css)`、`queryAll(css, limit=10000)`。前者返回第一个匹配元素或 null。后者按文档顺序返回匹配项，同一个元素命中多个选择器只返回一次。元素查询只搜索后代。选择器上限 64 KiB，结果上限可设为 1 到 100000，超出时抛出 `ValueError`。
- `tag()` 返回本地标签名，`parent()` 返回父元素或 null，`children()` 按顺序返回直接子元素，最多 100000 个，不含文本和注释。`text()` 拼接后代文本，包括 script 和 style 的内容，不计算布局或可见性。
- `attribute(name)` 返回属性值，缺失时为 null，存在但未赋值时为空串。`setAttribute(name, value)` 接收未经转义的值。`removeAttribute(name)` 返回是否删除了已有属性。属性名最多 1024 字节，属性值最多 1 MiB，更新后可立即重新查询。
- `innerHTML()`、`outerHTML()` 分别序列化元素内容和整个元素，`doc.html()` 序列化完整文档。单次字符串输出上限 16 MiB。输出反映解析后的结构，原始引号、大小写和可省略标签可能发生变化。解析和序列化不会清除不可信脚本或危险属性。
- 每个元素保持文档存活。同一文档请串行访问。显式 `close()` 后所有元素一同失效，再次访问抛出 `RuntimeError`。可以多次关闭。
- 兼容原有 7 个辅助接口。`escape` 继续转义 &、<、> 和双引号，已取消旧版约 500 字节的截断。`isVoidElement` 支持大小写混写的 HTML 标签名。

## 构建和对照

在仓库根目录使用 Python 3.12 以上、CMake 和 GCC。Windows 使用 MinGW Makefiles。工作目录位于仓库外。

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check html5 --fetch
```

验证器按 SHA-256 校验 Lexbor 源码和 Python 对照依赖，编译动态库，打包上游 LICENSE、NOTICE，解压后运行检查、JIT 和 AOT。Python 对照包从外部缓存导入，不安装到系统。用 html5lib 1.1 对照 20 份文档的 123 个元素，比较元素顺序、父标签、文本、id 和 data-id，覆盖错误嵌套、表格、外来元素与实体。对[编辑样本](test/edited.xl)新增的 257 项执行移除和移动，再用 html5lib 独立核对剩余 205 项的顺序、属性、子元素及前后文本。另用 html5lib 的片段解析接口对照 14 种父元素中的 20 个片段，核对 61 个元素及其父标签、属性和文本。另测查询、修改、序列化后回读、无效输入和资源生命周期。第二次在不同目录重建并比较归档。

也可用 `--input` 逐项指定缓存的 Lexbor 压缩包和三个 Python wheel，省略 `--fetch`。验证完成后自动回收临时目录，试用时解开候选归档，令 `XLANG_PACKAGE_PATH` 指向其中的 `extlibs`。运行 AOT 程序时还要能从程序旁或动态库搜索路径加载包内的动态库。
