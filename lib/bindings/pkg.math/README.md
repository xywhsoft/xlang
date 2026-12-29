# pkg.math 2.1.1

纯 xlang 数值计算扩展。使用完整包名 `import pkg.math`。函数直接接收浮点数组或单变量函数，输入数组不会被修改。

```xl
import pkg.math

func crossing(float x) as float
    return x * x - 2.0
end

func main(...) as int
    array<float> samples = [7.0, 2.0, 3.0, 4.0]
    println(pkg.math.mean(samples))
    println(pkg.math.median(samples))
    println(pkg.math.bisect(crossing, 0.0, 2.0))
    return 0
end
```

[完整范例](examples/measurements.xl) 还演示定积分和输出精度设置。

## 数组和统计

| 接口 | 约定 |
| --- | --- |
| `sum(values)`、`mean(values)` | 补偿求和。均值遇到总和溢出时先除以样本数再累加 |
| `variance(values, sample=false)`、`stddev(values, sample=false)` | 默认总体统计量。样本模式以 n−1 为分母，至少要有两个观测值。用最大偏差缩放并修正均值舍入，直接求标准差可以避免先算方差时的溢出 |
| `quantile(values, probability)`、`median(values)` | 概率在闭区间 [0, 1]。对副本堆排序，在零起始位置 (n−1)p 做线性插值。时间复杂度 O(n log n)，额外空间 O(n) |
| `dot(left, right)`、`norm(values)`、`distance(left, right)` | 分别为补偿点积、欧氏范数和欧氏距离。两个向量必须等长 |
| `linspace(start, stop, count)` | 等距网格，支持递减。数量为 1 时只返回起点，否则包含两个端点。数量上限 100 万 |

空数组的和与范数均为零。两个空向量的点积和距离也是零。其余统计量需要非空数据。只接受有限浮点数。补偿求和不能消除所有舍入误差，乘积、部分和或结果超出浮点范围时可能抛出 `ValueError`，特别小的结果也可能下溢到零。

## 两列数据的关系

[传感器趋势范例](examples/trend.xl)把时间与同一时刻的读数配对，计算两列的协方差、相关系数和拟合直线。两组数据必须等长、非空且各项有限。

- `covariance(x, y, sample=false)` 求总体协方差。设 sample 为 true 时用样本协方差，分母为 n−1，至少需要两对数据。
- `correlation(x, y)` 求皮尔逊相关系数，返回范围在 [−1, 1]。任一列为常量均抛出 `ValueError`。
- `LinearFit(x, y)` 按最小二乘法拟合带截距的直线。横坐标必须有变化。纵坐标可以是常量。用 `slope()`、`intercept()` 读取斜率和截距，`predict(x)` 计算预测值。模型不保留输入数组。

计算时使用 `ilogb` 读取正有限偏差的二进制指数，分别按二的整数次幂缩放两列偏差，单独保留均值的舍入修正。预测在样本中心附近计算，以减少大数相减的精度损失。时间复杂度 O(n)，额外空间 O(1)。协方差可能超出浮点范围，即使相关系数仍可表示。无效输入、斜率下溢至零或结果溢出时抛出 `ValueError`。外推结果取决于数据与直线假设。

## 单变量函数

- `bisect(f, start, stop, tolerance=1.0e-12, maxIterations=128)` 用二分法在递增区间上求根。调用方需要保证函数连续，端点函数值异号或至少一端为零。容差为横坐标的绝对误差，最大迭代次数允许 1 到 4096。无法在限制内达到容差时抛出 `RuntimeError`。
- `integrate(f, start, stop, intervals=1024)` 用复合 Simpson 公式求定积分。子区间数为 2 到 100 万的偶数，反向积分自动变号，零长度区间返回零。对不连续或快速振荡的函数，请调整步数并自行检查收敛。
- 两者都要求回调签名为 `func(float) as float`，非法参数及非有限函数值抛出 `ValueError`。
- 兼容旧有 `add_one`、`base`、`available`、`last_error` 和原始导出名。`version()` 更新到 2.1.1。`add_one` 在有符号整数上界抛出异常。

## 验证

在仓库根目录用 Python 3.12 以上运行，指定仓库外的工作目录。

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check pkg.math
```

验证器在解压后运行检查、JIT 和 AOT。用固定种子生成 70 组向量，原有 840 个结果与 Python statistics、math.fsum、hypot 和 dist 对照。新增 412 次配对统计及拟合对照，Python 端使用 Fraction 精确计算均值和中心积。相对容差为 3×10⁻¹³，参考值为零时要求精确相等。另有积分、求根、浮点边界、异常和旧接口测试。配对测试包含从最小正非正规数到最大有限二次幂的六档输入。第二次构建在独立目录比较扩展归档。验证完毕自动清除临时目录，只保留成品和小型验证记录。
