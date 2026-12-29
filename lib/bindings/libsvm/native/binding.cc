#include "xl_libsvm.h"
#include "svm.h"
#include "model_io.h"

#include <cmath>
#include <climits>
#include <limits>
#include <memory>
#include <mutex>
#include <set>
#include <vector>

namespace {
using Row = std::vector<svm_node>;

struct Model {
    int width;
    svm_parameter options{};
    // svm_train borrows node storage until svm_free_and_destroy_model.
    std::vector<Row> rows;
    std::vector<double> labels;
    std::unique_ptr<model_io::Loaded> loaded;
    svm_model *trained = nullptr;

    ~Model() {
        if (trained && !loaded) svm_free_and_destroy_model(&trained);
    }

    bool encode(Row &out, const double *x, int n) const {
        if (!x || n != width) return false;
        for (int i = 0; i < n; ++i) {
            if (!std::isfinite(x[i])) return false;
            if (x[i] != 0) out.push_back({i + 1, x[i]});
        }
        out.push_back({-1, 0});
        return true;
    }
};

void quiet(const char *) {}
constexpr double failure = std::numeric_limits<double>::quiet_NaN();
}

void *xl_svm_create(int width, int regression, int radial, double cost, double gamma, double epsilon) {
    try {
        if (width <= 0 || !(cost > 0) || !std::isfinite(cost) || !std::isfinite(gamma) ||
            gamma < 0 || !std::isfinite(epsilon) || epsilon < 0) return nullptr;
        // This DLL links its own copy of LIBSVM.
        static std::once_flag once;
        std::call_once(once, [] { svm_set_print_string_function(quiet); });
        auto model = std::make_unique<Model>();
        model->width = width;
        auto &p = model->options;
        p.svm_type = regression ? EPSILON_SVR : C_SVC;
        p.kernel_type = radial ? RBF : LINEAR;
        p.C = cost;
        p.gamma = gamma ? gamma : 1.0 / width;
        p.p = epsilon;
        p.eps = 0.001;
        p.cache_size = 64;
        p.shrinking = 1;
        return model.release();
    } catch (...) { return nullptr; }
}

void *xl_svm_load(const char *path, int width, long long maxBytes) {
    if (!path || !*path || width <= 0 || maxBytes <= 0) return nullptr;
    try {
        auto model = std::make_unique<Model>();
        model->width = width;
        model->loaded = std::make_unique<model_io::Loaded>();
        model->loaded->load(path, width, maxBytes);
        model->trained = &model->loaded->view;
        return model.release();
    } catch (...) { return nullptr; }
}

void xl_svm_close(void *owner) {
    delete static_cast<Model *>(owner);
}

int xl_svm_add(void *owner, double target, const double *row, int width) {
    auto *m = static_cast<Model *>(owner);
    if (!m || m->trained || !std::isfinite(target) || m->rows.size() >= INT_MAX / 2) return 0;
    if (m->options.svm_type == C_SVC &&
        (std::trunc(target) != target || target < INT_MIN || target > INT_MAX)) return 0;
    try {
        Row copy;
        if (!m->encode(copy, row, width)) return 0;
        m->rows.push_back(std::move(copy));
        try { m->labels.push_back(target); }
        catch (...) { m->rows.pop_back(); throw; }
        return 1;
    } catch (...) { return -1; }
}

static int train_model(void *owner, bool probability) {
    auto *m = static_cast<Model *>(owner);
    if (!m || m->trained || m->rows.size() < 2) return 0;
    try {
        if (probability && m->options.svm_type != C_SVC) return -2;
        // LIBSVM computes the pair count with signed int multiplication.
        if (m->options.svm_type == C_SVC && m->labels.size() > 46340) {
            std::set<int> classes;
            for (double label : m->labels) {
                classes.insert(static_cast<int>(label));
                if (classes.size() > 46340) return -3;
            }
        }
        m->options.probability = probability;
        bool distinct = false;
        for (double label : m->labels) distinct |= label != m->labels.front();
        if (!distinct && m->options.svm_type == C_SVC) return 0;
        std::vector<svm_node *> samples;
        for (auto &row : m->rows) samples.push_back(row.data());
        svm_problem problem{static_cast<int>(samples.size()), m->labels.data(), samples.data()};
        if (svm_check_parameter(&problem, &m->options)) return 0;
        m->trained = svm_train(&problem, &m->options);
        return m->trained ? 1 : -1;
    } catch (...) { return -1; }
}

int xl_svm_train(void *owner) {
    return train_model(owner, false);
}

int xl_svm_train_probability(void *owner) {
    return train_model(owner, true);
}

int xl_svm_support_count(void *owner) {
    auto *m = static_cast<Model *>(owner);
    return m && m->trained ? svm_get_nr_sv(m->trained) : -1;
}

double xl_svm_predict(void *owner, const double *row, int width) {
    auto *m = static_cast<Model *>(owner);
    if (!m || !m->trained) return failure;
    try {
        Row query;
        if (!m->encode(query, row, width)) return failure;
        return svm_predict(m->trained, query.data());
    } catch (...) { return failure; }
}

int xl_svm_has_probability(void *owner) {
    auto *m = static_cast<Model *>(owner);
    // An SVR model may contain a noise scale in probA, not label probabilities.
    return m && m->trained && m->trained->param.svm_type == C_SVC &&
           svm_check_probability_model(m->trained);
}

// Copy the label order and scores into one owned result. Predictions on another
// row and closing the original model cannot invalidate an in-flight read.
struct Distribution {
    std::vector<int> labels;
    std::vector<double> scores;
};

void *xl_svm_predict_probability(void *owner, const double *row, int width) {
    auto *m = static_cast<Model *>(owner);
    if (!xl_svm_has_probability(owner)) return nullptr;
    try {
        Row query;
        if (!m->encode(query, row, width)) return nullptr;
        const int classes = svm_get_nr_class(m->trained);
        auto result = std::make_unique<Distribution>();
        result->labels.resize(classes);
        result->scores.resize(classes);
        svm_get_labels(m->trained, result->labels.data());
        svm_predict_probability(m->trained, query.data(), result->scores.data());
        double sum = 0;
        for (double p : result->scores) {
            if (!std::isfinite(p) || p < 0 || p > 1) return nullptr;
            sum += p;
        }
        if (std::abs(sum - 1.0) > 1e-8) return nullptr;
        return result.release();
    } catch (...) { return nullptr; }
}

int xl_svm_probability_count(void *result) {
    auto *r = static_cast<Distribution *>(result);
    return r ? static_cast<int>(r->scores.size()) : 0;
}

int xl_svm_probability_label(void *result, int i) {
    auto *r = static_cast<Distribution *>(result);
    return i >= 0 && i < xl_svm_probability_count(result) ? r->labels[i] : 0;
}

double xl_svm_probability_value(void *result, int i) {
    auto *r = static_cast<Distribution *>(result);
    return i >= 0 && i < xl_svm_probability_count(result) ? r->scores[i] : failure;
}

void xl_svm_probability_free(void *result) {
    delete static_cast<Distribution *>(result);
}

int xl_svm_export(void *owner, const char *path) {
    auto *m = static_cast<Model *>(owner);
    if (!m || !m->trained || !path || !*path) return 0;
    try {
        model_io::save(*m->trained, path);
        return 1;
    } catch (...) { return 0; }
}
