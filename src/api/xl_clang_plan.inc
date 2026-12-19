/* Serialize the selected graph, including transitive package edges. Never
 * rediscover libraries by scanning host directories after a cross build. */
static int xlPlanString(xvalue* obj,const char* key,const char* text)
{
    return xrtValueObjectSetNew(obj,xrtStrView(key),xrtValueString(xrtStrView(text?text:"")));
}

static int xlPlanStrings(xvalue* obj,const char* key,char* const* items,size_t count)
{
    xvalue* list=xrtValueArray();
    if (!list || !xrtValueObjectSetNew(obj,xrtStrView(key),list)) return 0;
    for (size_t i=0;i<count;i++)
        if (!xrtValueArrayAppendNew(list,xrtValueString(xrtStrView(items[i])))) return 0;
    return 1;
}

static int xlClangPlan(XLClangJob* j,const XL_StringList* extra,const char* output)
{
    const XL6_ClangOptions* c=j->cfg;
    if (!c->plan) return 1;
    XL6_ImportDeps* d=&j->unit->importDeps;
    xvalue *o=xrtValueObject(),*packages=NULL;
    int ok=o && xlPlanString(o,"format","xlang-build-plan-1") && xlPlanString(o,"target",xl6TargetName(c->target)) &&
        xlPlanString(o,"host",xl6TargetName(XL6_HOST_TARGET)) && xlPlanString(o,"backend","clang") &&
        xlPlanString(o,"compiler",c->compiler) && xlPlanString(o,"sysroot",c->sysroot) &&
        xlPlanString(o,"profile",c->profile) && xlPlanString(o,"optimization",c->optimization) &&
        xlPlanString(o,"output",output) && xlPlanString(o,"triple",j->triple+9) &&
        xlPlanString(o,"activity",!c->activity?"":j->xgeActivity?"xge-v1":"native-v1") &&
        xrtValueObjectSetNew(o,xrtStrView("apiLevel"),xrtValueInt(c->target==XL6_TARGET_ANDROID?c->apiLevel:0)) &&
        xrtValueObjectSetNew(o,xrtStrView("cacheHits"),xrtValueInt(j->cacheHits)) &&
        xrtValueObjectSetNew(o,xrtStrView("cacheMisses"),xrtValueInt(j->cacheMisses)) &&
        xlPlanStrings(o,"projectLinks",j->ctx->linkLibraries.items,j->ctx->linkLibraries.count) &&
        xlPlanStrings(o,"cSources",d->cSources.items,d->cSources.count) &&
        xlPlanStrings(o,"projectSources",extra?extra->items:NULL,extra?extra->count:0) &&
        xlPlanStrings(o,"includeDirs",d->includeDirs.items,d->includeDirs.count) &&
        xlPlanStrings(o,"links",d->links.items,d->links.count) &&
        xlPlanStrings(o,"loadlibs",d->loadlibs.items,d->loadlibs.count) &&
        xlPlanStrings(o,"xrtModules",d->xrtModules.items,d->xrtModules.count) &&
        xlPlanStrings(o,"runtimeSymbols",d->runtimeSymbols.items,d->runtimeSymbols.count) &&
        (packages=xrtValueArray()) && xrtValueObjectSetNew(o,xrtStrView("packages"),packages);
    for (size_t i=0;ok && i<d->packageInfoCount;i++) {
        const XL6_ImportPackageInfo* p=&d->packageInfos[i];
        xvalue* entry=xrtValueObject();
        ok=entry && xrtValueArrayAppendNew(packages,entry) &&
            xlPlanString(entry,"name",p->name) && xlPlanString(entry,"version",p->version) &&
            xlPlanString(entry,"abiVersion",p->abiVersion) && xlPlanString(entry,"dir",p->dir) &&
            xrtValueObjectSetNew(entry,xrtStrView("minApi"),xrtValueInt(p->minApi)) &&
            xlPlanStrings(entry,"requires",p->requiredNativeFeatures.items,p->requiredNativeFeatures.count) &&
            xlPlanStrings(entry,"provides",p->providedNativeFeatures.items,p->providedNativeFeatures.count) &&
            xlPlanStrings(entry,"dependencies",p->dependencies.items,p->dependencies.count);
    }
    if (ok) ok=xrtJsonStringifyFile(c->plan,o,true);
    xrtValueRelease(o);
    if (!ok) xlSetError2(j->ctx,"cannot write Clang build plan",c->plan);
    return ok;
}
