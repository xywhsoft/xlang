using Model = std::shared_ptr<cppjieba::HMMModel>;
using Emissions = std::vector<std::pair<cppjieba::Rune, double>>;

static_assert(cppjieba::HMMModel::B == 0 && cppjieba::HMMModel::E == 1 &&
              cppjieba::HMMModel::M == 2 && cppjieba::HMMModel::S == 3 &&
              cppjieba::HMMModel::STATUS_SUM == 4);

XL_EXPORT Model *xl_jieba_model_open(const char *path)
{
    return read_result<Model>([&](Model &model) { model = std::make_shared<cppjieba::HMMModel>(path); });
}

XL_EXPORT void xl_jieba_model_close(Model *model) { delete model; }

// emitProbVec points inside the model. The implicit C++ copy constructor
// leaves those pointers referring to the source, even after it is freed.
static Model copy_model(const cppjieba::HMMModel &source)
{
    auto model = std::make_shared<cppjieba::HMMModel>(source);
    model->emitProbVec = {&model->emitProbB, &model->emitProbE, &model->emitProbM, &model->emitProbS};
    return model;
}

XL_EXPORT Model *xl_jieba_model_copy(const JiebaHandle *owner)
{
    return read_result<Model>([&](Model &model) { model = copy_model(*(*owner)->GetHMMModel()); });
}

XL_EXPORT int xl_jieba_model_load(Model *handle, const char *path)
{
    return change_dictionary([&] {
        // LoadModel merges emissions. Publish only a fully parsed update, at
        // the address already borrowed by any dependent segmenters.
        auto &target = **handle;
        auto next = copy_model(target);
        next->LoadModel(path);
        std::swap(target.startProb, next->startProb);
        std::swap(target.transProb, next->transProb);
        for (size_t i = 0; i < target.emitProbVec.size(); ++i)
            target.emitProbVec[i]->swap(*next->emitProbVec[i]);
        return 1;
    });
}

XL_EXPORT Words *xl_jieba_model_lines(const Model *handle, const char *path)
{
    return read_result<Words>([&](Words &out) {
        std::ifstream input;
        cppjieba::OpenInputFile(input, path);
        if (!input.is_open()) throw DictionaryError();
        std::string line;
        while ((*handle)->GetLine(input, line))
            out.emplace_back(line, 0, 0, 0);
        if (input.bad()) throw DictionaryError();
    });
}

XL_EXPORT int xl_jieba_model_label(const Model *model, int state)
{
    return static_cast<unsigned char>((*model)->statMap[state]);
}

XL_EXPORT void xl_jieba_model_set_label(Model *model, int state, int value)
{
    (*model)->statMap[state] = static_cast<char>(value);
}

XL_EXPORT double xl_jieba_model_start(const Model *model, int state)
{
    return (*model)->startProb[state];
}

XL_EXPORT void xl_jieba_model_set_start(Model *model, int state, double value)
{
    (*model)->startProb[state] = value;
}

XL_EXPORT double xl_jieba_model_transition(const Model *model, int from, int to)
{
    return (*model)->transProb[from][to];
}

XL_EXPORT void xl_jieba_model_set_transition(Model *model, int from, int to, double value)
{
    (*model)->transProb[from][to] = value;
}

XL_EXPORT double xl_jieba_model_emission(const Model *model, int state, uint32_t scalar, double fallback)
{
    return (*model)->GetEmitProb((*model)->emitProbVec[state], scalar, fallback);
}

XL_EXPORT int xl_jieba_model_set_emission(Model *model, int state, uint32_t scalar, double value)
{
    return change_dictionary([&] {
        (*(*model)->emitProbVec[state])[scalar] = value;
        return 1;
    });
}

XL_EXPORT int xl_jieba_model_remove_emission(Model *model, int state, uint32_t scalar)
{
    return (*model)->emitProbVec[state]->erase(scalar) != 0;
}

XL_EXPORT void xl_jieba_model_clear_emissions(Model *model, int state)
{
    (*model)->emitProbVec[state]->clear();
}

XL_EXPORT int xl_jieba_model_load_emissions(Model *model, int state, const char *line)
{
    return change_dictionary([&] {
        auto &target = *(*model)->emitProbVec[state];
        auto next = target;
        if (!(*model)->LoadEmitProb(line, next)) return 0;
        target.swap(next);
        return 1;
    });
}

XL_EXPORT Emissions *xl_jieba_model_entries(const Model *model, int state)
{
    return read_result<Emissions>([&](Emissions &items) {
        const auto &source = *(*model)->emitProbVec[state];
        items.assign(source.begin(), source.end());
    });
}

XL_EXPORT void xl_jieba_emissions_close(Emissions *items) { delete items; }
XL_EXPORT size_t xl_jieba_emissions_size(const Emissions *items) { return items->size(); }
XL_EXPORT uint32_t xl_jieba_emissions_scalar(const Emissions *items, size_t index) { return (*items)[index].first; }
XL_EXPORT double xl_jieba_emissions_value(const Emissions *items, size_t index) { return (*items)[index].second; }
