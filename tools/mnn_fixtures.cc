// Generate small, deterministic CPU fixtures with the upstream FlatBuffers schema.
// No converter, model download or inference library is required here.
#include <fstream>
#include <stdexcept>
#include "MNN_generated.h"

using namespace MNN;

struct Graph {
    NetT net;

    template<typename T>
    T &op(const char *name, OpType kind, OpParameter tag, std::vector<int> inputs) {
        std::unique_ptr<OpT> node(new OpT);
        node->inputIndexes = inputs;
        node->outputIndexes = {int(net.tensorName.size())};
        node->type = kind;
        node->name = name;
        node->main.type = tag;
        auto *value = new T;
        node->main.value = value;
        net.tensorName.push_back(name);
        net.oplists.emplace_back(std::move(node));
        return *value;
    }

    void input(const char *name, std::vector<int> dims, DataType type = DataType_DT_FLOAT,
               MNN_DATA_FORMAT format = MNN_DATA_FORMAT_NCHW) {
        auto &in = op<InputT>(name, OpType_Input, OpParameter_Input, {});
        in.dims = dims;
        in.dtype = type;
        in.dformat = format;
    }

    void binary(const char *name, BinaryOpOperation kind, int left, int right) {
        auto &op2 = op<BinaryOpT>(name, OpType_BinaryOp, OpParameter_BinaryOp, {left, right});
        op2.opType = kind;
        op2.T = DataType_DT_FLOAT;
    }

    void constant(const char *name, std::vector<int> dims, std::vector<float> data) {
        auto &blob = op<BlobT>(name, OpType_Const, OpParameter_Blob, {});
        blob.dims = dims;
        blob.dataType = DataType_DT_FLOAT;
        blob.dataFormat = MNN_DATA_FORMAT_NCHW;
        blob.float32s = data;
    }

    void save(const char *path, std::vector<std::string> outputs) {
        net.outputName = outputs;
        net.sourceType = NetSource_CAFFE;
        net.tensorNumber = int(net.tensorName.size());
        flatbuffers::FlatBufferBuilder buf;
        FinishNetBuffer(buf, Net::Pack(buf, &net));
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char *>(buf.GetBufferPointer()), buf.GetSize());
        if (!file) throw std::runtime_error(path);
    }
};

int main() {
    Graph cls;
    cls.input("data", {2, 4});
    cls.constant("weights", {4, 3}, {1, -1, 0.25f, 0.5f, 0, 1, -0.5f, 0.75f, 1, 0, 1, -1});
    cls.op<MatMulT>("dense", OpType_MatMul, OpParameter_MatMul, {0, 1}).T = DataType_DT_FLOAT;
    cls.constant("bias", {3}, {0.125f, -0.375f, 0.25f});
    cls.binary("logits", BinaryOpOperation_ADD, 2, 3);
    cls.op<AxisT>("prob", OpType_Softmax, OpParameter_Axis, {4}).axis = 1;
    cls.save("classifier.mnn", {"prob"});

    Graph ops;
    ops.input("right", {2, 3});
    ops.input("left", {2, 3});
    ops.binary("difference", BinaryOpOperation_SUB, 1, 0);
    ops.binary("add", BinaryOpOperation_ADD, 1, 0);
    ops.save("ops.mnn", {"difference", "add"});

    Graph relu;
    relu.input("x", {1, 3});
    relu.op<ReluT>("y", OpType_ReLU, OpParameter_Relu, {0});
    relu.save("relu.mnn", {"y"});

    Graph image;
    image.input("pixels", {1, 2, 2, 3}, DataType_DT_FLOAT, MNN_DATA_FORMAT_NHWC);
    image.op<AxisT>("channels", OpType_Softmax, OpParameter_Axis, {0}).axis = 3;
    image.save("image.mnn", {"channels"});

    Graph ints;
    ints.input("data", {2, 2}, DataType_DT_INT32);
    ints.op<ReluT>("out", OpType_ReLU, OpParameter_Relu, {0});
    ints.save("integers.mnn", {"out"});

    Graph dynamic;
    dynamic.input("data", {-1, 2});
    dynamic.op<ReluT>("out", OpType_ReLU, OpParameter_Relu, {0});
    dynamic.save("dynamic.mnn", {"out"});
}
