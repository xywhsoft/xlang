#pragma once

#include "svm.h"
#include <algorithm>
#include <charconv>
#include <climits>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <map>
#include <numeric>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace model_io {

// Read the sparse LIBSVM text format without changing the process locale.
// Numeric fields must consume their complete token. Row separators matter.
inline void require(bool ok) {
    if (!ok) throw std::runtime_error("Invalid LIBSVM model");
}

struct Fields {
    std::string_view rest;

    std::string_view next() {
        size_t start = rest.find_first_not_of(" \t\r");
        if (start == rest.npos) {
            rest = {};
            return {};
        }
        rest.remove_prefix(start);
        auto value = rest.substr(0, rest.find_first_of(" \t\r"));
        rest.remove_prefix(value.size());
        return value;
    }

    template <class T> static T parse(std::string_view token) {
        require(!token.empty());
        T result{};
        auto end = token.data() + token.size();
        auto parsed = std::from_chars(token.data(), end, result);
        require(parsed.ec == std::errc{} && parsed.ptr == end && std::isfinite(result));
        return result;
    }

    template <class T> T number() { return parse<T>(next()); }

    template <class T> T single() {
        T result = number<T>();
        require(next().empty());
        return result;
    }

    template <class T> void list(std::vector<T> &values, size_t n) {
        for (size_t i = 0; i < n; ++i) values.push_back(number<T>());
        require(next().empty());
    }
};

// A loaded model borrows storage here instead of using LIBSVM's malloc/free
// ownership. Publish the pointer arrays only once all vectors are stable.
struct Loaded {
    svm_model view{};
    std::vector<int> labels, counts;
    std::vector<double> rho, probA, probB;
    std::vector<std::vector<double>> coefficients;
    std::vector<double *> columns;
    std::vector<svm_node> nodes;
    std::vector<svm_node *> rows;

    void load(const char *path, int width, long long maxBytes) {
        std::ifstream input(std::filesystem::u8path(path), std::ios::binary | std::ios::ate);
        auto length = static_cast<std::streamoff>(input.tellg());
        require(length > 0 && length <= maxBytes);
        input.seekg(0);
        std::map<std::string, std::string> header;
        std::string line;
        while (true) {
            require(bool(std::getline(input, line)));
            Fields fields{line};
            auto name = fields.next();
            if (name == "SV") {
                require(fields.next().empty());
                break;
            }
            require(!name.empty() && header.size() < 11);
            require(header.emplace(std::string(name), std::string(fields.rest)).second);
        }
        auto task = Fields{header.at("svm_type")};
        auto type = task.next();
        bool classification = type == "c_svc";
        require((classification || type == "epsilon_svr") && task.next().empty());
        auto kernel = Fields{header.at("kernel_type")};
        auto name = kernel.next();
        require((name == "linear" || name == "rbf") && kernel.next().empty());
        view.param.svm_type = classification ? C_SVC : EPSILON_SVR;
        view.param.kernel_type = name == "linear" ? LINEAR : RBF;
        if (view.param.kernel_type == RBF) {
            view.param.gamma = Fields{header.at("gamma")}.single<double>();
            require(view.param.gamma >= 0);
            header.erase("gamma");
        }
        int classes = view.nr_class = Fields{header.at("nr_class")}.single<int>();
        int total = view.l = Fields{header.at("total_sv")}.single<int>();
        // Upstream routines compute classes * (classes - 1) in signed int.
        require(classes >= 2 && classes <= 46340 && (classification || classes == 2));
        require(total >= (classification ? 1 : 0) && total <= length / (classes - 1));
        int pairs = classes * (classes - 1) / 2;
        Fields{header.at("rho")}.list(rho, pairs);
        view.rho = rho.data();
        if (classification) {
            Fields{header.at("label")}.list(labels, classes);
            Fields{header.at("nr_sv")}.list(counts, classes);
            require(std::set<int>(labels.begin(), labels.end()).size() == labels.size());
            require(*std::min_element(counts.begin(), counts.end()) >= 0);
            require(std::accumulate(counts.begin(), counts.end(), 0LL) == total);
            view.label = labels.data();
            view.nSV = counts.data();
            header.erase("label");
            header.erase("nr_sv");
        }
        if (header.count("probA")) {
            Fields{header.at("probA")}.list(probA, pairs);
            view.probA = probA.data();
            header.erase("probA");
            if (classification) {
                Fields{header.at("probB")}.list(probB, pairs);
                view.probB = probB.data();
                header.erase("probB");
            }
        }
        // Only svm_type, kernel_type, nr_class, total_sv, rho remain.
        require(header.size() == 5);
        header.clear();

        coefficients.resize(classes - 1);
        std::vector<size_t> offsets;
        for (int i = 0; i < total; ++i) {
            require(bool(std::getline(input, line)));
            Fields row{line};
            for (auto &col : coefficients) col.push_back(row.number<double>());
            offsets.push_back(nodes.size());
            int last = 0;
            while (true) {
                auto pair = row.next();
                if (pair.empty()) break;
                size_t colon = pair.find(':');
                require(colon != pair.npos);
                int index = Fields::parse<int>(pair.substr(0, colon));
                require(index > last && index <= width);
                nodes.push_back({index, Fields::parse<double>(pair.substr(colon + 1))});
                last = index;
            }
            nodes.push_back({-1, 0});
        }
        while (std::getline(input, line)) require(Fields{line}.next().empty());
        require(input.eof() && !input.bad());
        for (size_t index : offsets) rows.push_back(nodes.data() + index);
        for (auto &col : coefficients) columns.push_back(col.data());
        view.SV = rows.data();
        view.sv_coef = columns.data();
    }
};

// Emit the same fields as svm_save_model with full double precision for
// features as well as coefficients. The caller replaces the destination.
inline void save(const svm_model &m, const char *path) {
    std::ofstream output(std::filesystem::u8path(path), std::ios::binary);
    output.exceptions(std::ios::badbit | std::ios::failbit);
    output.imbue(std::locale::classic());
    output << std::setprecision(17);
    output << "svm_type " << (m.param.svm_type == C_SVC ? "c_svc" : "epsilon_svr")
           << "\nkernel_type " << (m.param.kernel_type == LINEAR ? "linear" : "rbf") << '\n';
    if (m.param.kernel_type == RBF) output << "gamma " << m.param.gamma << '\n';
    output << "nr_class " << m.nr_class << "\ntotal_sv " << m.l << '\n';
    auto emit = [&](const char *name, const auto *values, int length) {
        if (!values) return;
        output << name;
        for (int i = 0; i < length; ++i) {
            require(std::isfinite(values[i]));
            output << ' ' << values[i];
        }
        output << '\n';
    };
    require(m.nr_class >= 2 && m.nr_class <= 46340);
    int pairs = m.nr_class * (m.nr_class - 1) / 2;
    emit("rho", m.rho, pairs);
    emit("label", m.label, m.nr_class);
    emit("probA", m.probA, pairs);
    emit("probB", m.probB, pairs);
    emit("nr_sv", m.nSV, m.nr_class);
    output << "SV\n";
    for (int i = 0; i < m.l; ++i) {
        for (int j = 0; j < m.nr_class - 1; ++j) {
            require(std::isfinite(m.sv_coef[j][i]));
            output << m.sv_coef[j][i] << ' ';
        }
        for (const svm_node *node = m.SV[i]; node->index != -1; ++node)
            output << node->index << ':' << node->value << ' ';
        output << '\n';
    }
    output.close();
}

}  // namespace model_io
