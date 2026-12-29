#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void *xl_svm_create(int width, int regression, int radial, double cost, double gamma, double epsilon);
void *xl_svm_load(const char *path, int width, long long maxBytes);
void xl_svm_close(void *owner);
int xl_svm_add(void *owner, double target, const double *row, int width);
int xl_svm_train(void *owner);
int xl_svm_train_probability(void *owner);
int xl_svm_has_probability(void *owner);
void *xl_svm_predict_probability(void *owner, const double *row, int width);
int xl_svm_probability_count(void *result);
int xl_svm_probability_label(void *result, int i);
double xl_svm_probability_value(void *result, int i);
void xl_svm_probability_free(void *result);
int xl_svm_support_count(void *owner);
double xl_svm_predict(void *owner, const double *row, int width);
int xl_svm_export(void *owner, const char *path);

#ifdef __cplusplus
}
#endif
