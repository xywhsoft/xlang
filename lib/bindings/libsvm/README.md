# libsvm 2.0.0

用 [LIBSVM 3.36](https://github.com/cjlin1/libsvm/tree/v336) 训练 C-SVC 分类器或 ε-SVR 回归器，支持线性核和径向基核。使用仓库外独立构建的原生库，保留上游 COPYRIGHT。兼容 1.0.0 的名称、核函数和损失函数调用。

## 构建与验证

在 xlang 仓库根目录运行，使用本机 x64 的 xlang、Python 3 和支持 C++17 的 g++。

```powershell
python -B tools/check_ml_extlibs.py libsvm --work D:/xlang-dev-materials/core-extlibs --fetch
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
- `save(filename)` 直接写入上游模型文件，会覆盖同名文件。请选择可写的新路径。Windows 使用上游窄字符路径接口，跨环境推荐 ASCII 路径。上游保存过程会临时调整区域设置，应避免与依赖区域设置的其他代码并发。包内暂不加载外部模型。
- 单个实例按顺序使用，`close()` 可重复调用，析构也会释放原生对象。多个模型彼此独立。

验证包含[多分类和回归](test/tasks.xl)、[参数及生命周期错误](test/errors.xl)、[非线性分类与导出](test/model_export.xl)。导出测试在隔离目录中运行，两个模型文件分别由独立构建的上游 `svm-predict` 复核。
