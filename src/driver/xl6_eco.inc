/* Keep package components consistent with xlpm. The name is inserted
 * into an in-memory import, so path syntax and escapes are invalid. */
static int xlcPmValidName(const char* name)
{
    int first=1;
    if (!name || strlen(name)>240) return 0;
    for (const char* p=name; *p; ++p) {
        char c=*p;
        if (!first && (c=='.' || c=='-')) {
            first=1;
            continue;
        }
        if (!(c=='_' || (c>='A' && c<='Z') || (c>='a' && c<='z') ||
              (!first && c>='0' && c<='9'))) return 0;
        first=0;
    }
    return !first;
}

/* Use the regular front end for explanation, including observed manifest
 * paths, graph diagnostics and local overrides. No package code is run. */
static int xlcPmCommand(int argc,char** argv)
{
    const char* usage =
        "xl pm explain <package> [--target name] [--cc clang] [--extlibs dir]\n"
        "xl pm search [text] | info <name> | download <name[@version]> [--out file.xlpkg]\n"
        "xl pm init <publisher.name> | pack [dir] | login --token-stdin | logout\n"
        "xl pm pack-set <dir> --out file.xlset | inspect <file.xlpkg|file.xlset> [--target name]\n"
        "xl pm review --project file.xlp [--target name] [--json]\n"
        "xl pm publish <file.xlpkg> [--draft|--submit] [--revision N] | sync | audit\n"
        "xl pm add <name[@version]|file.xlpkg> | remove <name> | update <name>\n"
        "xl pm mirror --out <directory> | add <name@range> | update <name@range>\n"
        "xl pm list | outdated | explain <name> --project file.xlp\n"
        "xl pm restore [--locked] [--offline] [--from file.xlbundle] | export --out file.xlbundle\n"
        "Options: --project file.xlp --target name --source sdk|dir --json --dry-run --allow-native\n";
    if (argc == 2 || (argc == 3 && (!strcmp(argv[2],"--help") || !strcmp(argv[2],"-h")))) {
        xl6ConsolePuts(XL6_CONSOLE_STDOUT,usage);
        return 0;
    }
    static const char* commands[]={"init","pack","pack-set","inspect","review","search","info","download","login","logout",
        "publish","add","remove","restore","update","list","outdated","export","sync","audit","mirror"};
    for (size_t i=0;i<sizeof(commands)/sizeof(*commands);i++)
        if (!strcmp(argv[2],commands[i])) return xlPmExec((const char**)argv+2,(size_t)argc-2);
    if (!strcmp(argv[2],"explain") && xlcShellHasFlag(argc,argv,"--project"))
        return xlPmExec((const char**)argv+2,(size_t)argc-2);
    if (argc<4 || strcmp(argv[2],"explain") || !xlcPmValidName(argv[3])) {
        xl6ConsolePuts(XL6_CONSOLE_STDERR,usage);
        return 1;
    }
    char source[288];
    if (strchr(argv[3],'-'))
        snprintf(source,sizeof(source),"import \"%s\" as xl_package_probe\n",argv[3]);
    else
        snprintf(source,sizeof(source),"import %s\n",argv[3]);
    char** args=xrtMalloc((size_t)argc*sizeof(char*));
    if (!args) return 1;
    args[0]=argv[0];args[1]="check";args[2]="__explain__.xl";
    for (int i=4;i<argc;i++) args[i-1]=argv[i];
    args[argc-1]=NULL;
    XLC_Context* ctx=xlcShellCreateContext(argc-1,args);
    int ok=ctx && xlcAddSourceString(ctx,args[2],source) && xlcCheckWithSources(ctx,NULL);
    if (ctx) xlcDestroyContext(ctx);
    xlToolClear();
    xrtFree(args);
    return ok?0:1;
}

/* Full native check in a private output directory. No installed binary is
 * replaced and no target entry point is invoked, including on native hosts. */
static int xlcNativeCheck(int argc,char** argv)
{
    if (argc<4 || xlcShellHasFlag(argc,argv,"--json") || xlcShellHasFlag(argc,argv,"-o") ||
        xlcShellHasFlag(argc,argv,"--emit-header") || xlcShellHasFlag(argc,argv,"--static") ||
        xlcShellHasFlag(argc,argv,"--debug") || xlcShellHasFlag(argc,argv,"--plan-json")) {
        xl6ConsolePuts(XL6_CONSOLE_STDERR,"--check-native requires a Clang build input without output or JSON options\n");
        return 1;
    }
    char *base=xrtPathTemp(),*dir=base?xrtDirTemp(base,"xl-check-",NULL):NULL;
    char *output=dir?xrtPathJoin(dir,"checked.bin"):NULL;
    char **args=xrtMalloc((size_t)(argc+5)*sizeof(char*));
    int rc=1;
    if (args && output) {
        int n=0;
        args[n++]=argv[0];args[n++]="build";args[n++]=argv[2];
        args[n++]="-o";args[n++]=output;
        if (!xlcShellHasFlag(argc,argv,"--cc")) { args[n++]="--cc";args[n++]="clang"; }
        for (int i=3;i<argc;i++) if (strcmp(argv[i],"--check-native")) args[n++]=argv[i];
        args[n]=NULL;
        const char* cc=xlcShellFindValue(n,args,"--cc",3);
        if (cc && !strcmp(cc,"clang"))
            rc=xlcShellRunWithFile(n,args,xlcShellDoBuild);
        if (!rc) xl6ConsolePuts(XL6_CONSOLE_STDOUT,"native link OK (not run)\n");
    }
    xrtFree(args);xrtFree(output);xrtFree(base);
    if (dir) { xrtDirRemoveAll(dir);xrtFree(dir); }
    return rc;
}
