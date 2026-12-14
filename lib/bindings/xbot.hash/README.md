# xbot.hash（可选源码包）

基于 `imagehash` 的 64 位 aHash、dHash 和 pHash：`HashImage(path, algorithm="phash")`、`CompareHash(left, right)`、`CompareImages(left, right, algorithm="phash")`。相似度为 `1 - 汉明距离/64`；两次哈希必须使用相同算法及兼容版本。感知哈希用于图片整体相似度，不是大图找小图或语义定位。图像读取与算法依赖 `imagehash` 的正式包和它的轻量图片依赖。

在仓库根、当前 Windows 发行版资源存在的情况下：`XLANG_PACKAGE_PATH=<repo>/lib/bindings` 后运行 `release/win_x64/xl.exe run lib/bindings/xbot.hash/test/hash_test.xl`。未进行真实图库识别率或跨平台验收。
