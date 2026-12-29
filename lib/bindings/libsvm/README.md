# libsvm 2.2.0

用 [LIBSVM 3.36](https://github.com/cjlin1/libsvm/tree/v336) 训练 C-SVC 分类器或 ε-SVR 回归器，能直接载入上游文本模型进行预测。支持线性核和径向基核。使用仓库外独立构建的原生库，保留上游 COPYRIGHT。兼容 1.0.0 的名称、核函数和损失函数调用。

## 构建与验证

在 xlang 仓库根目录运行，使用本机 x64 的 xlang、Python 3 和支持 C++17 的 g++。

```powershell
python -B tools/core_package_store.py --check libsvm --store D:/xlang-dev-materials/core-extlibs/packages --fetch
```

脚本校验上游源码摘要，独立构建两次并比对归档，保留 ZIP 和验证记录，自动回收临时目录。已有锁定源码归档时，可用 `--input D:/xlang-dev-materials/core-extlibs/downloads/libsvm-v336.tar.gz` 代替 `--fetch`。将验证记录中 `retainedArchive` 指定的 ZIP 解压到独立目录。把该包的父目录 `extlibs` 设为当前终端的 `XLANG_PACKAGE_PATH` 即可运行[分类范例](examples/classify.xl)。发布独立程序时要将包内 `native` 中的库置于可加载位置。Windows 可放在 EXE 旁。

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
- `train()` 至少需要两条记录，分类需要不同标签。类别数上限 46,340 来自 LIBSVM 计算类别对数使用的整数范围，实际可用规模还受内存限制。训练后输入冻结，`supportCount()` 和 `predict(row)` 分别返回支持向量数和预测值。模型保留训练行直至关闭，适用于能装入内存的数据。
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

## 分类概率

[完整范例](examples/probability.xl)先训练二分类器，再从返回值中选择概率最高的类别。已经用上游 `svm-train -b 1` 训练的 C-SVC 文本模型可以直接加载。

```xlang
import libsvm

// 根据两类样本训练分类器，按模型的标签顺序读取概率。
auto model = libsvm.Model(1,kernel="linear")
try
    for i in range(12)
        float x = 1.0 + float(i) / 10.0
        model.add(-1.0,[-x])
        model.add(1.0,[x])
    end
    model.train(probability=true)
    auto scores = model.predictProbability([1.5])
    assert scores.length == 2
    auto best = scores[0]
    for item in scores
        if item.probability > best.probability then best = item end
    end
    assert best.label == 1 and best.probability > 0.5
    println(best.label)
finally
    model.close()
end
```

- `train()` 默认关闭概率估计。C-SVC 可以用 `train(probability=true)` 开启 LIBSVM 的交叉验证和概率校准，训练耗时更长，分折有随机性。需要复用相同校准参数时请保存模型。小样本的概率估计可能不可靠。
- 训练或加载后，`supportsProbability()` 表示是否具备分类概率参数。普通分类模型和 ε-SVR 返回 `false`，即使回归文件里有 `probA`。回归噪声尺度不能解释为类别概率。
- `predictProbability(row)` 返回 `array<libsvm.ClassProbability>`，每项含整数 `label` 和浮点数 `probability`，顺序与 `svm-predict -b 1` 的表头一致。标签可能为负数，不能用作下标。选概率最大项时遇到相等值保留第一项。原有 `predict(row)` 使用分类投票，结果有时和最大概率标签不同。多分类概率估计需要与类别数平方成正比的临时空间。
- 不具备分类概率参数时调用 `predictProbability`、在回归训练时请求分类概率、查询向量维度错误或含非有限值，均抛出 `ValueError`。模型尚未训练或已经关闭时查询会抛出 `RuntimeError`。

[概率测试](test/probability_models.xl)覆盖二分类、三分类、重载、投票与概率分歧、缺失的校准参数和误用。验证脚本还用上游 `svm-predict -b 1` 读取两个上游模型和一个 xlang 训练的模型，每个模型比对 32 条预测的标签、列顺序和全部概率。命令行会截短小数，允许绝对误差 1e-6。
