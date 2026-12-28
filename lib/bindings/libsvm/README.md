# libsvm 2.1.0

用 [LIBSVM 3.36](https://github.com/cjlin1/libsvm/tree/v336) 训练 C-SVC 分类器或 ε-SVR 回归器，能直接载入上游文本模型进行预测。支持线性核和径向基核。使用仓库外独立构建的原生库，保留上游 COPYRIGHT。兼容 1.0.0 的名称、核函数和损失函数调用。

## 构建与验证

在 xlang 仓库根目录运行，使用本机 x64 的 xlang、Python 3 和支持 C++17 的 g++。

```powershell
python -B tools/check_ml_extlibs.py libsvm --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

首次运行下载锁定的源码归档，已有匹配归档时可去掉 `--fetch`。每次创建单独的工作目录，最后一行给出验证通过的包路径。把该包的父目录 `extlibs` 设为当前终端的 `XLANG_PACKAGE_PATH` 即可运行[分类范例](examples/classify.xl)。发布独立程序时要将包内 `native` 中的库置于可加载位置。Windows 可放在 EXE 旁。

```xlang
import libsvm

auto model = libsvm.Model(1, task = "EPSILON_SVR", kernel = "linear", cost = 100.0)
model.add(1.0, [0.0])
model.add(3.0, [1.0])
model.add(5.0, [2.0])
model.train()
println(model.predict([1.5]))
model.close()
```

## 接口与限制

- `Model(dimensions, task, kernel, cost, gamma, epsilon)` 默认使用 `C_SVC`、`rbf`、1、0、0.1。gamma 为零时训练采用维度的倒数。cost 必须为正数，gamma 和回归损失的 epsilon 不能为负数。
- `add(target, row)` 复制训练行，行宽固定，分类标签必须是 32 位有符号整数。训练集和查询需要使用相同的特征顺序和缩放方式。
- `train()` 至少需要两条记录，分类需要不同标签。训练后输入冻结，`supportCount()` 和 `predict(row)` 分别返回支持向量数和预测值。模型保留训练行直至关闭，适用于能装入内存的数据。
- `save(filename)` 保存兼容上游的稀疏文本模型，支持中文路径。在同目录写临时文件，成功关闭后再替换目标。保留双精度浮点往返需要的有效数字，避免导出时截短特征值。文件可能包含原训练样本，按训练数据的保密要求保存。
- `libsvm.load(filename, dimensions, maxBytes=67108864)` 读取可信本地模型文件。dimensions 传训练时的原始维度，文件里没有保存全零尾列，无法自动推断。支持上述两种任务和核函数，也保留上游概率参数，`predict` 返回标签或回归值。加载后可直接预测、查询支持向量数和重新导出，不能追加样本或重新训练。
- maxBytes 限制输入文件大小，默认 64 MiB。展开稀疏向量和系数还要额外内存。文件不存在、超限、格式不兼容、特征列超出维度等情况抛出 `IOError`。读写使用独立的数值格式，不调整进程区域设置。
- 单个实例按顺序使用，`close()` 可重复调用，析构也会释放原生对象。多个模型彼此独立。

验证包含[多分类和回归](test/tasks.xl)、[参数及生命周期错误](test/errors.xl)、[非线性分类与导出](test/model_export.xl)。导出测试在隔离目录中运行，两个模型文件分别由独立构建的上游 `svm-predict` 复核。

## 从文件预测

[完整例子](examples/reload.xl)会创建临时训练集，保存模型后重新打开。已有三列特征的模型时，可直接调用下面的代码。

```xlang
import libsvm

auto model = libsvm.load("classifier.model", 3)
println(model.predict([0.8, 0.0, 1.0]))
model.close()
```

[重载和边界测试](test/import.xl)覆盖重新导出、零支持向量回归、重复标签、计数异常、非有限值以及稀疏列序错误。验证脚本另用上游 `svm-train` 生成带概率信息的四个模型，分别对 32 条样本比较 `svm-predict` 与 xlang 预测值。再由上游读取 xlang 重存的文件，逐个复核预测输出。
